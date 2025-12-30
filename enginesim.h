#ifndef ENGINESIM_H
#define ENGINESIM_H

#include <cmath>
#include <random>
#include <chrono>
#include <fstream>
#include <string>
#include <map>
#include <vector>
#include <iomanip>
#include <algorithm>
#include <ctime>

// ----------------- 常量 -----------------
static constexpr double DT_SIM   = 0.005;      // 5 ms
static constexpr double RATED_N  = 40000.0;    // 额定转速
static constexpr double INIT_TEMP = 20.0;      // 初始温度
static constexpr double MAX_FUEL = 20000.0;    // 满油

// ----------------- 小工具 -----------------
inline std::string timestampForFilename()
{
    using namespace std::chrono;
    auto t  = system_clock::now();
    std::time_t tt = system_clock::to_time_t(t);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &tt);
#else
    localtime_r(&tt, &local);
#endif
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y%m%d_%H%M%S", &local);
    return std::string(buf);
}

struct NoiseGen {
    std::mt19937 rng;
    std::normal_distribution<double> dist;
    NoiseGen() : rng(std::random_device{}()), dist(0.0, 1.0) {}
    double gauss(double sigma) { return dist(rng) * sigma; }
    double uni(double a, double b) {
        std::uniform_real_distribution<double> d(a, b);
        return d(rng);
    }
};

static NoiseGen g_noise;

// ----------------- 状态 / 告警枚举 -----------------
enum class EnginePhase {
    OFF,
    STARTING_LINEAR,
    STARTING_LOG,
    STABLE,
    SHUTDOWN
};

enum class AlarmLevel {
    NONE,
    INFO,      // 白色（单传感器故障）
    CAUTION,   // 琥珀
    WARNING    // 红色
};

enum class AlarmType {
    // 传感器异常
    N_SENSOR_SINGLE_FAIL,    // 单个转速传感器故障（无效值）
    N_SENSOR_SIDE_FAIL,      // 单发转速传感器全失效
    T_SENSOR_SINGLE_FAIL,    // 单个 EGT 传感器故障
    T_SENSOR_SIDE_FAIL,      // 单发 EGT 传感器全失效
    N_OR_T_BOTH_ENG_FAIL,    // 双发 N 或双发 T 传感器故障

    // 燃油异常
    LOW_FUEL,                // 余量 < 1000
    FUEL_QTY_FAIL,           // 余量传感器无效
    FUEL_FLOW_HIGH,          // 流速 > 50

    // 转速异常
    N_OVERSPEED1,            // 105% <
    N_OVERSPEED2,            // 120% <  -> 停车

    // 温度异常
    T_OVER_START1,           // 启动阶段 T > 850
    T_OVER_START2,           // 启动阶段 T > 1000 -> 停车
    T_OVER_STABLE1,          // 稳态 T > 950
    T_OVER_STABLE2           // 稳态 T > 1100 -> 停车
};

struct EngineTrueState {
    double N;           // r/min
    double T;           // °C
    EnginePhase phase;
    double phaseTime;   // 当前阶段持续时间
};

struct FuelState {
    double C;       // 余量
    double V_cmd;   // 指令流速（单位/s）
};

struct EngineSensors {
    double N1, N2;
    bool   N1_valid, N2_valid;

    double T1, T2;
    bool   T1_valid, T2_valid;
};

struct FuelSensors {
    double C;
    bool   C_valid;

    double V;
    bool   V_valid;
};

struct Alarm {
    AlarmType type;
    AlarmLevel level;
    std::string message;   // 英文文本，如 "L N1 OVERSPEED 1"
};

// ----------------- 数据记录器 -----------------
class DataLogger {
    std::ofstream dataCsv;
    std::ofstream alarmLog;
    std::map<AlarmType, double> lastAlarmLogTime;
public:
    DataLogger() {
        std::string ts = timestampForFilename();
        dataCsv.open("engine_data_" + ts + ".csv");
        alarmLog.open("engine_alarm_" + ts + ".log");

        if (dataCsv.is_open()) {
            dataCsv << "time,"
                    << "N_L,N1_L,N2_L,T_L,T1_L,T2_L,"
                    << "N_R,N1_R,N2_R,T_R,T1_R,T2_R,"
                    << "C,V\n";
        }
    }

    void logData(double t,
                 const EngineTrueState& left,  const EngineSensors& ls,
                 const EngineTrueState& right, const EngineSensors& rs,
                 const FuelState& fuel, const FuelSensors& fs)
    {
        if (!dataCsv.is_open()) return;
        dataCsv << std::fixed << std::setprecision(3)
                << t << ","
                << left.N  << "," << ls.N1 << "," << ls.N2 << ","
                << left.T  << "," << ls.T1 << "," << ls.T2 << ","
                << right.N << "," << rs.N1 << "," << rs.N2 << ","
                << right.T << "," << rs.T1 << "," << rs.T2 << ","
                << fs.C    << "," << fs.V << "\n";
    }

    void logAlarm(double t, const Alarm& a) {
        if (!alarmLog.is_open()) return;
        double last = lastAlarmLogTime[a.type];
        if (t - last < 5.0) return;    // 5s 内同一种告警只记录一次
        lastAlarmLogTime[a.type] = t;

        alarmLog << std::fixed << std::setprecision(3)
                 << "[" << t << "] " << a.message << "\n";
    }
};

// ----------------- 发动机模型 -----------------
class EngineModel {
public:
    EngineTrueState trueState;
    EngineSensors   sensors;
    double thrustScale;

    EngineModel() {
        trueState.N = 0;
        trueState.T = INIT_TEMP;
        trueState.phase = EnginePhase::OFF;
        trueState.phaseTime = 0.0;
        thrustScale = 1.0;

        sensors.N1 = sensors.N2 = 0;
        sensors.T1 = sensors.T2 = INIT_TEMP;
        sensors.N1_valid = sensors.N2_valid = true;
        sensors.T1_valid = sensors.T2_valid = true;
    }

    double N_percent() const {
        return trueState.N / RATED_N * 100.0;
    }

    void resetThrustScale() {
        thrustScale = 1.0;
    }

    void applyThrustScale(double factor) {
        thrustScale = std::clamp(thrustScale * factor, 0.7, 1.3);
    }

    void start() {
        if (trueState.phase == EnginePhase::OFF ||
            trueState.phase == EnginePhase::SHUTDOWN) {
            trueState.phase = EnginePhase::STARTING_LINEAR;
            trueState.phaseTime = 0.0;
        }
    }

    void stop() {
        // 停车阶段，进入 SHUTDOWN，10s 内转速 / 温度下降
        if (trueState.phase != EnginePhase::OFF &&
            trueState.phase != EnginePhase::SHUTDOWN) {
            trueState.phase = EnginePhase::SHUTDOWN;
            trueState.phaseTime = 0.0;
        }
    }

    void forceShutdown() {
        trueState.phase = EnginePhase::OFF;
        trueState.phaseTime = 0.0;
        trueState.N = 0;
        trueState.T = INIT_TEMP;
    }

    void step(double dt, const FuelState& /*fuel*/) {
        trueState.phaseTime += dt;

        switch (trueState.phase) {
        case EnginePhase::OFF:
            trueState.N = 0;
            trueState.T = INIT_TEMP;
            break;
        case EnginePhase::STARTING_LINEAR: {
            double dN = 10000.0 * dt;   // 1e4 r/s
            trueState.N += dN;
            trueState.T += 10.0 * dt;
            if (trueState.phaseTime >= 2.0) {
                trueState.phase = EnginePhase::STARTING_LOG;
                trueState.phaseTime = 0.0;
            }
            break;
        }
        case EnginePhase::STARTING_LOG: {
            double t = trueState.phaseTime + 1.001;
            double N_target = 23000.0 * std::log10(t) + 20000.0;
            double T_target = 900.0   * std::log10(t) + INIT_TEMP;
            trueState.N += (N_target - trueState.N) * 0.3;
            trueState.T += (T_target - trueState.T) * 0.3;

            if (N_percent() >= 95.0) {
                trueState.phase = EnginePhase::STABLE;
                trueState.phaseTime = 0.0;
            }
            break;
        }
        case EnginePhase::STABLE: {
            double baseN = 0.98 * RATED_N * thrustScale;
            trueState.N = baseN + g_noise.gauss(0.005 * baseN);
            double baseT = 800.0 * thrustScale;
            trueState.T = baseT + g_noise.gauss(0.02 * baseT);
            break;
        }
        case EnginePhase::SHUTDOWN: {
            double tau = 10.0;
            double factor = std::exp(-trueState.phaseTime / tau);
            trueState.N = std::max(0.0, trueState.N * factor);
            trueState.T = INIT_TEMP + (trueState.T - INIT_TEMP) * factor;
            if (trueState.phaseTime >= 10.0 || trueState.N < 100.0) {
                forceShutdown();
            }
            break;
        }
        }

        // 限幅
        if (trueState.N < 0) trueState.N = 0;
        if (trueState.N > 1.25 * RATED_N) trueState.N = 1.25 * RATED_N;
        trueState.T = std::min(1200.0, std::max(-5.0, trueState.T));

        // 生成传感器读数（根据 valid 标志加噪声或设置 NAN）
        if (sensors.N1_valid)
            sensors.N1 = trueState.N + g_noise.gauss(0.003 * std::max(trueState.N, 1.0));
        else
            sensors.N1 = NAN;
        if (sensors.N2_valid)
            sensors.N2 = trueState.N + g_noise.gauss(0.003 * std::max(trueState.N, 1.0));
        else
            sensors.N2 = NAN;

        if (sensors.T1_valid)
            sensors.T1 = trueState.T + g_noise.gauss(5.0);
        else
            sensors.T1 = NAN;
        if (sensors.T2_valid)
            sensors.T2 = trueState.T + g_noise.gauss(5.0);
        else
            sensors.T2 = NAN;
    }
};

// ----------------- 燃油模型 -----------------
class FuelModel {
public:
    FuelState trueState;
    FuelSensors sensors;

    FuelModel() {
        trueState.C = MAX_FUEL;
        trueState.V_cmd = 0;
        sensors.C = MAX_FUEL;
        sensors.V = 0;
        sensors.C_valid = true;
        sensors.V_valid = true;
    }

    void reset() {
        trueState.C = MAX_FUEL;
        trueState.V_cmd = 0;
    }

    void setBaseFlow(double v) {
        trueState.V_cmd = std::max(0.0, std::min(50.0, v));
    }

    void addThrustDelta(double d) {
        setBaseFlow(trueState.V_cmd + d);
    }

    void step(double dt) {
        double dC = trueState.V_cmd * dt;
        trueState.C = std::max(0.0, trueState.C - dC);

        if (sensors.C_valid)
            sensors.C = trueState.C + g_noise.gauss(5.0);
        else
            sensors.C = NAN;
        if (sensors.V_valid)
            sensors.V = trueState.V_cmd +
                        g_noise.gauss(0.03 * std::max(trueState.V_cmd, 1.0));
        else
            sensors.V = NAN;
    }
};

// ----------------- 告警系统 -----------------
class AlarmSystem {
public:
    std::vector<Alarm> activeAlarms;
    std::map<AlarmType, double> activeUntil;

    void clearExpired(double t) {
        std::vector<Alarm> keep;
        for (auto &a : activeAlarms) {
            if (activeUntil[a.type] > t)
                keep.push_back(a);
        }
        activeAlarms.swap(keep);
    }

    void addOrRefresh(const Alarm& a, double t) {
        activeUntil[a.type] = t + 5.0;     // 显示持续 5s
        for (auto &x : activeAlarms) {
            if (x.type == a.type) {
                x.level   = a.level;
                x.message = a.message;
                return;
            }
        }
        activeAlarms.push_back(a);
    }

    void evaluate(double t,
                  const EngineModel& left, const EngineModel& right,
                  const FuelModel& fuel,
                  bool startingL, bool startingR,
                  bool stableL,   bool stableR,
                  DataLogger& logger)
    {
        clearExpired(t);

        const auto &ls = left.sensors;
        const auto &rs = right.sensors;
        const auto &fs = fuel.sensors;
        bool running = (left.trueState.phase != EnginePhase::OFF &&
                        left.trueState.phase != EnginePhase::SHUTDOWN) ||
                       (right.trueState.phase != EnginePhase::OFF &&
                        right.trueState.phase != EnginePhase::SHUTDOWN);

        // 1. 传感器异常
        auto checkSensorFail = [&](const EngineSensors& s,
                                   const std::string& side) {
            int nFail = (!s.N1_valid) + (!s.N2_valid);
            int tFail = (!s.T1_valid) + (!s.T2_valid);
            if (nFail == 1) {
                Alarm a{AlarmType::N_SENSOR_SINGLE_FAIL, AlarmLevel::INFO,
                        side + " N1 SENSOR FAIL"};
                addOrRefresh(a, t);
                logger.logAlarm(t, a);
            } else if (nFail == 2) {
                Alarm a{AlarmType::N_SENSOR_SIDE_FAIL, AlarmLevel::CAUTION,
                        side + " N1 SIDE FAIL"};
                addOrRefresh(a, t);
                logger.logAlarm(t, a);
            }
            if (tFail == 1) {
                Alarm a{AlarmType::T_SENSOR_SINGLE_FAIL, AlarmLevel::INFO,
                        side + " EGT SENSOR FAIL"};
                addOrRefresh(a, t);
                logger.logAlarm(t, a);
            } else if (tFail == 2) {
                Alarm a{AlarmType::T_SENSOR_SIDE_FAIL, AlarmLevel::CAUTION,
                        side + " EGT SIDE FAIL"};
                addOrRefresh(a, t);
                logger.logAlarm(t, a);
            }
        };
        checkSensorFail(ls, "L");
        checkSensorFail(rs, "R");

        bool bothNInvalid =
            (!ls.N1_valid && !ls.N2_valid) &&
            (!rs.N1_valid && !rs.N2_valid);
        bool bothTInvalid =
            (!ls.T1_valid && !ls.T2_valid) &&
            (!rs.T1_valid && !rs.T2_valid);

        if (bothNInvalid || bothTInvalid) {
            std::string msg;
            if (bothNInvalid && !bothTInvalid)
                msg = "BOTH ENGINE N1 SENSORS FAIL - SHUTDOWN";
            else if (!bothNInvalid && bothTInvalid)
                msg = "BOTH ENGINE EGT SENSORS FAIL - SHUTDOWN";
            else
                msg = "BOTH ENGINE SENSORS FAIL - SHUTDOWN";

            Alarm a{AlarmType::N_OR_T_BOTH_ENG_FAIL, AlarmLevel::WARNING, msg};
            addOrRefresh(a, t);
            logger.logAlarm(t, a);
        }

        // 2. 燃油异常
        if (running && fs.C_valid && fs.C < 1000.0) {
            Alarm a{AlarmType::LOW_FUEL, AlarmLevel::CAUTION, "LOW FUEL"};
            addOrRefresh(a, t);
            logger.logAlarm(t, a);
        }
        if (!fs.C_valid) {
            Alarm a{AlarmType::FUEL_QTY_FAIL, AlarmLevel::WARNING,
                    "FUEL QTY SENSOR FAIL"};
            addOrRefresh(a, t);
            logger.logAlarm(t, a);
        }
        if (fs.V_valid && fs.V > 50.0) {
            Alarm a{AlarmType::FUEL_FLOW_HIGH, AlarmLevel::CAUTION,
                    "FUEL FLOW HIGH"};
            addOrRefresh(a, t);
            logger.logAlarm(t, a);
        }

        // 3. 转速异常
        auto checkOverspeed = [&](const EngineModel& eng,
                                  const std::string& side) {
            double n1 = eng.N_percent();
            if (n1 > 120.0) {
                Alarm a{AlarmType::N_OVERSPEED2, AlarmLevel::WARNING,
                        side + " N1 OVERSPEED 2"};
                addOrRefresh(a, t);
                logger.logAlarm(t, a);
            } else if (n1 > 105.0) {
                Alarm a{AlarmType::N_OVERSPEED1, AlarmLevel::CAUTION,
                        side + " N1 OVERSPEED 1"};
                addOrRefresh(a, t);
                logger.logAlarm(t, a);
            }
        };
        checkOverspeed(left,  "L");
        checkOverspeed(right, "R");

        // 4. 温度异常
        auto avgEGT = [](const EngineSensors& s) -> double {
            double sum = 0; int cnt = 0;
            if (s.T1_valid) { sum += s.T1; ++cnt; }
            if (s.T2_valid) { sum += s.T2; ++cnt; }
            if (cnt == 0) return NAN;
            return sum / cnt;
        };
        double egtL = avgEGT(ls);
        double egtR = avgEGT(rs);

        auto checkTemp = [&](double egt, bool starting, bool stable,
                             const std::string& side) {
            if (std::isnan(egt)) return;
            if (starting) {
                if (egt > 1000.0) {
                    Alarm a{AlarmType::T_OVER_START2, AlarmLevel::WARNING,
                            side + " EGT OVER START 2"};
                    addOrRefresh(a, t);
                    logger.logAlarm(t, a);
                } else if (egt > 850.0) {
                    Alarm a{AlarmType::T_OVER_START1, AlarmLevel::CAUTION,
                            side + " EGT OVER START 1"};
                    addOrRefresh(a, t);
                    logger.logAlarm(t, a);
                }
            }
            if (stable) {
                if (egt > 1100.0) {
                    Alarm a{AlarmType::T_OVER_STABLE2, AlarmLevel::WARNING,
                            side + " EGT OVER TEMP 2"};
                    addOrRefresh(a, t);
                    logger.logAlarm(t, a);
                } else if (egt > 950.0) {
                    Alarm a{AlarmType::T_OVER_STABLE1, AlarmLevel::CAUTION,
                            side + " EGT OVER TEMP 1"};
                    addOrRefresh(a, t);
                    logger.logAlarm(t, a);
                }
            }
        };
        checkTemp(egtL, startingL, stableL, "L");
        checkTemp(egtR, startingR, stableR, "R");
    }
};

// ----------------- 异常测试场景枚举 -----------------
// 方便“产生 14 种异常情况的数据”
enum class FaultScenario {
    None = 0,
    // 1~5: 传感器异常
    SingleN1SensorLeft,       // 单个转速传感器故障
    SingleEngineNFailLeft,    // 左发转速双传感器故障
    SingleEGTSensorLeft,      // 单个EGT传感器故障
    SingleEngineEGTFailLeft,  // 左发EGT双传感器故障
    BothEngineNFail,          // 双发转速传感器故障
    BothEngineEGTFail,        // 双发EGT传感器故障

    // 6~8: 燃油异常
    LowFuel,                  // 燃油余量 < 1000
    FuelQtyFail,              // 余量传感器无效
    FuelFlowHigh,             // 流速 > 50

    // 9~10: 转速异常
    Overspeed1Left,           // 左发超转1
    Overspeed2Left,           // 左发超转2

    // 11~14: 温度异常
    OverTempStart1Left,       // 启动阶段超温1
    OverTempStart2Left,       // 启动阶段超温2
    OverTempStable1Left,      // 稳态超温3
    OverTempStable2Left       // 稳态超温4
};

// ----------------- 总体仿真器 -----------------
class EngineSystemSim {
public:
    EngineModel left;
    EngineModel right;
    FuelModel fuel;
    AlarmSystem alarms;
    DataLogger logger;
    double simTime = 0.0;

    // 当前异常测试场景（默认 None 不注入故障）
    FaultScenario currentFault = FaultScenario::None;

    void pressStart() {
        left.start();
        right.start();
        left.resetThrustScale();
        right.resetThrustScale();
        fuel.setBaseFlow(0.0);
    }

    void pressStop() {
        left.stop();
        right.stop();
        fuel.setBaseFlow(0.0);
    }

    void thrustUp() {
        if (stopActive()) return;
        fuel.addThrustDelta(1.0);
        applyThrustChange(true);
    }

    void thrustDown() {
        if (stopActive()) return;
        fuel.addThrustDelta(-1.0);
        applyThrustChange(false);
    }

    void setFaultScenario(FaultScenario fs) {
        currentFault = fs;
    }

    void step(double dt) {
        simTime += dt;

        bool startingLinear = (left.trueState.phase == EnginePhase::STARTING_LINEAR ||
                               right.trueState.phase == EnginePhase::STARTING_LINEAR);
        bool startingLog = (left.trueState.phase == EnginePhase::STARTING_LOG ||
                            right.trueState.phase == EnginePhase::STARTING_LOG);

        // 启动线性阶段燃油流速：5 单位 / s
        if (startingLinear) {
            double tL = (left.trueState.phase == EnginePhase::STARTING_LINEAR)
                            ? left.trueState.phaseTime : 0.0;
            double tR = (right.trueState.phase == EnginePhase::STARTING_LINEAR)
                            ? right.trueState.phaseTime : 0.0;
            double t = std::max(tL, tR);
            double v = std::min(10.0, 5.0 * t);
            fuel.setBaseFlow(v);
        }

        // 启动 LOG 阶段燃油流速
        if (!startingLinear && startingLog) {
            double t = std::max(left.trueState.phaseTime,
                                right.trueState.phaseTime) + 1.0;
            double v = 42.0 * std::log10(t) + 10.0;
            fuel.setBaseFlow(v);
        }

        fuel.step(dt);
        left.step(dt, fuel.trueState);
        right.step(dt, fuel.trueState);

        // 注入异常场景（覆盖传感器 valid / 读数 / 状态）
        applyFaultScenario();

        bool startingL = (left.trueState.phase == EnginePhase::STARTING_LINEAR ||
                          left.trueState.phase == EnginePhase::STARTING_LOG);
        bool startingR = (right.trueState.phase == EnginePhase::STARTING_LINEAR ||
                          right.trueState.phase == EnginePhase::STARTING_LOG);
        bool stableL   = (left.trueState.phase == EnginePhase::STABLE);
        bool stableR   = (right.trueState.phase == EnginePhase::STABLE);

        // 计算告警
        alarms.evaluate(simTime, left, right, fuel,
                        startingL, startingR, stableL, stableR,
                        logger);

        // 记录数据
        logger.logData(simTime, left.trueState, left.sensors,
                       right.trueState, right.sensors,
                       fuel.trueState, fuel.sensors);

        // 红色告警触发自动停车：双发传感器故障 / 超转2 / 启动超温2 / 稳态超温4
        bool needShutdown = false;
        for (const auto &a : alarms.activeAlarms) {
            if (a.type == AlarmType::N_OR_T_BOTH_ENG_FAIL ||
                a.type == AlarmType::N_OVERSPEED2 ||
                a.type == AlarmType::T_OVER_START2 ||
                a.type == AlarmType::T_OVER_STABLE2) {
                needShutdown = true;
                break;
            }
        }
        if (needShutdown) {
            left.stop();
            right.stop();
            fuel.setBaseFlow(0.0);
        }
    }

private:
    bool stopActive() const {
        return left.trueState.phase == EnginePhase::SHUTDOWN ||
               right.trueState.phase == EnginePhase::SHUTDOWN ||
               left.trueState.phase == EnginePhase::OFF ||
               right.trueState.phase == EnginePhase::OFF;
    }

    void applyThrustChange(bool up) {
        double delta = g_noise.uni(0.03, 0.05);
        double factor = up ? (1.0 + delta) : (1.0 - delta);
        left.applyThrustScale(factor);
        right.applyThrustScale(factor);
    }

    void applyFaultScenario() {
        using FS = FaultScenario;

        // 先恢复传感器 valid，避免场景之间“残留”
        auto resetSensors = [&]() {
            left.sensors.N1_valid  = true;
            left.sensors.N2_valid  = true;
            left.sensors.T1_valid  = true;
            left.sensors.T2_valid  = true;
            right.sensors.N1_valid = true;
            right.sensors.N2_valid = true;
            right.sensors.T1_valid = true;
            right.sensors.T2_valid = true;
            fuel.sensors.C_valid   = true;
            fuel.sensors.V_valid   = true;
        };
        resetSensors();

        switch (currentFault) {
        case FS::None:
        default:
            break;

        // --- 传感器异常 ---
        case FS::SingleN1SensorLeft: {
            left.sensors.N1_valid = false;
            left.sensors.N1 = NAN;
            break;
        }
        case FS::SingleEngineNFailLeft: {
            left.sensors.N1_valid = false;
            left.sensors.N2_valid = false;
            left.sensors.N1 = NAN;
            left.sensors.N2 = NAN;
            break;
        }
        case FS::SingleEGTSensorLeft: {
            left.sensors.T1_valid = false;
            left.sensors.T1 = NAN;
            break;
        }
        case FS::SingleEngineEGTFailLeft: {
            left.sensors.T1_valid = false;
            left.sensors.T2_valid = false;
            left.sensors.T1 = NAN;
            left.sensors.T2 = NAN;
            break;
        }
        case FS::BothEngineNFail: {
            left.sensors.N1_valid  = left.sensors.N2_valid  = false;
            right.sensors.N1_valid = right.sensors.N2_valid = false;
            left.sensors.N1 = left.sensors.N2 = NAN;
            right.sensors.N1 = right.sensors.N2 = NAN;
            break;
        }
        case FS::BothEngineEGTFail: {
            left.sensors.T1_valid  = left.sensors.T2_valid  = false;
            right.sensors.T1_valid = right.sensors.T2_valid = false;
            left.sensors.T1 = left.sensors.T2 = NAN;
            right.sensors.T1 = right.sensors.T2 = NAN;
            break;
        }

        // --- 燃油异常 ---
        case FS::LowFuel: {
            fuel.trueState.C = 500.0;
            fuel.sensors.C   = 500.0;
            fuel.sensors.C_valid = true;
            break;
        }
        case FS::FuelQtyFail: {
            fuel.sensors.C_valid = false;
            fuel.sensors.C = NAN;
            break;
        }
        case FS::FuelFlowHigh: {
            fuel.sensors.V_valid = true;
            fuel.sensors.V = 60.0;   // 传感器读数 > 50
            break;
        }

        // --- 转速异常 ---
        case FS::Overspeed1Left: {
            left.trueState.N = 1.06 * RATED_N; // 106%
            break;
        }
        case FS::Overspeed2Left: {
            left.trueState.N = 1.21 * RATED_N; // 121%
            break;
        }

        // --- 温度异常 ---
        case FS::OverTempStart1Left: {
            left.trueState.phase = EnginePhase::STARTING_LINEAR;
            left.trueState.T     = 860.0;
            break;
        }
        case FS::OverTempStart2Left: {
            left.trueState.phase = EnginePhase::STARTING_LINEAR;
            left.trueState.T     = 1010.0;
            break;
        }
        case FS::OverTempStable1Left: {
            left.trueState.phase = EnginePhase::STABLE;
            left.trueState.T     = 960.0;
            break;
        }
        case FS::OverTempStable2Left: {
            left.trueState.phase = EnginePhase::STABLE;
            left.trueState.T     = 1110.0;
            break;
        }
        }
    }
};

#endif // ENGINESIM_H
