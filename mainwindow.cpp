#include "mainwindow.h"
#include "ui_mainwindow.h"

#include <QTextEdit>
#include <QLabel>
#include <algorithm>
#include <initializer_list>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
    , timer(new QTimer(this))
{
    ui->setupUi(this);

    this->setStyleSheet("QMainWindow { background-color: black; }");
    ui->centralwidget->setStyleSheet("background-color: black; color: white;");

    ui->groupBoxAlarms->setStyleSheet(
        "QGroupBox {"
        "  border: 1px solid gray;"
        "  margin-top: 6px;"
        "  color: white;"
        "}"
        "QGroupBox::title {"
        "  subcontrol-origin: margin;"
        "  left: 10px;"
        "  padding: 0 3px 0 3px;"
        "}"
        );
    ui->txtAlarms->setStyleSheet(
        "QTextEdit {"
        "  background-color: black;"
        "  color: white;"
        "}"
        );

    initGauges();
    initFaultCombo();

    connect(timer, &QTimer::timeout,
            this, &MainWindow::onSimTick);
    timer->start(5); // 5 ms
}

MainWindow::~MainWindow()
{
    delete ui;
}

void MainWindow::initGauges()
{
    // N1 左右
    ui->gaugeN1L->setRange(0, 125);
    ui->gaugeN1L->setLabel("L N1");
    ui->gaugeN1L->setUnit("%");

    ui->gaugeN1R->setRange(0, 125);
    ui->gaugeN1R->setLabel("R N1");
    ui->gaugeN1R->setUnit("%");

    // EGT 左右
    ui->gaugeEGTL->setRange(-5, 1200);
    ui->gaugeEGTL->setLabel("L EGT");
    ui->gaugeEGTL->setUnit("°C");

    ui->gaugeEGTR->setRange(-5, 1200);
    ui->gaugeEGTR->setLabel("R EGT");
    ui->gaugeEGTR->setUnit("°C");

    // 初始样式
    ui->lblStartStatus->setStyleSheet("background-color: rgb(40,40,40); color: white;");
    ui->lblRunStatus->setStyleSheet("background-color: rgb(40,40,40); color: white;");
}

void MainWindow::initFaultCombo()
{
    using FS = FaultScenario;

    auto add = [this](const QString &text, FS fs) {
        ui->comboFault->addItem(text, static_cast<int>(fs));
    };

    ui->comboFault->clear();
    add("None", FS::None);

    // 传感器异常
    add("1. Single N1 sensor L",       FS::SingleN1SensorLeft);
    add("2. Single engine N fail L",   FS::SingleEngineNFailLeft);
    add("3. Single EGT sensor L",      FS::SingleEGTSensorLeft);
    add("4. Single engine EGT fail L", FS::SingleEngineEGTFailLeft);
    add("5. Both engines N fail",      FS::BothEngineNFail);
    add("6. Both engines EGT fail",    FS::BothEngineEGTFail);

    // 燃油异常
    add("7. Low fuel",         FS::LowFuel);
    add("8. Fuel qty sensor fail", FS::FuelQtyFail);
    add("9. Fuel flow > 50",   FS::FuelFlowHigh);

    // 转速异常
    add("10. Overspeed1 L",    FS::Overspeed1Left);
    add("11. Overspeed2 L",    FS::Overspeed2Left);

    // 温度异常
    add("12. OverTemp start1 L",  FS::OverTempStart1Left);
    add("13. OverTemp start2 L",  FS::OverTempStart2Left);
    add("14. OverTemp stable1 L", FS::OverTempStable1Left);
    add("15. OverTemp stable2 L", FS::OverTempStable2Left);

    ui->comboFault->setCurrentIndex(0);
}

// ---------- 槽函数 ----------

void MainWindow::onSimTick()
{
    sim.step(DT_SIM);
    updateDisplays();
}

void MainWindow::on_btnStart_clicked()
{
    sim.pressStart();
}

void MainWindow::on_btnStop_clicked()
{
    sim.pressStop();  // 停车优先级最高
}

void MainWindow::on_btnUp_clicked()
{
    sim.thrustUp();
}

void MainWindow::on_btnDown_clicked()
{
    sim.thrustDown();
}

void MainWindow::on_comboFault_currentIndexChanged(int)
{
    QVariant v = ui->comboFault->currentData();
    if (!v.isValid()) return;
    auto fs = static_cast<FaultScenario>(v.toInt());
    sim.setFaultScenario(fs);
}

// ---------- 工具函数 ----------

// 判定某个表盘是否无效（两传感器都坏）
bool MainWindow::invalidForGauge(const QString &key)
{
    if (key == "L_N") {
        const auto &s = sim.left.sensors;
        return !s.N1_valid && !s.N2_valid;
    }
    if (key == "R_N") {
        const auto &s = sim.right.sensors;
        return !s.N1_valid && !s.N2_valid;
    }
    if (key == "L_T") {
        const auto &s = sim.left.sensors;
        return !s.T1_valid && !s.T2_valid;
    }
    if (key == "R_T") {
        const auto &s = sim.right.sensors;
        return !s.T1_valid && !s.T2_valid;
    }
    return false;
}

// 根据告警选择颜色：NORMAL/INFO->白，CAUTION->琥珀，WARNING->红
QColor MainWindow::colorForAlarm(const QString &key)
{
    QColor color = Qt::white;
    AlarmLevel levelForThis = AlarmLevel::NONE;

    auto matchSide = [](const QString &msg, const QString &prefix) -> bool {
        return msg.startsWith(prefix);
    };
    auto matchParam = [](const QString &msg, const QString &kw) -> bool {
        return msg.contains(kw, Qt::CaseInsensitive);
    };

    for (const auto &a : sim.alarms.activeAlarms) {
        QString msg = QString::fromStdString(a.message);
        bool match = false;
        if (msg.contains("BOTH ENGINE SENSORS FAIL"))
            match = true;
        else if (key == "L_N" && (matchSide(msg, "L") || msg.contains("BOTH")))
            match = matchParam(msg, "N1");
        else if (key == "R_N" && (matchSide(msg, "R") || msg.contains("BOTH")))
            match = matchParam(msg, "N1");
        else if (key == "L_T" && (matchSide(msg, "L") || msg.contains("BOTH")))
            match = matchParam(msg, "EGT") || matchParam(msg, "TEMP");
        else if (key == "R_T" && (matchSide(msg, "R") || msg.contains("BOTH")))
            match = matchParam(msg, "EGT") || matchParam(msg, "TEMP");

        if (!match) continue;

        // 取最高级别
        if (a.level == AlarmLevel::WARNING) {
            levelForThis = AlarmLevel::WARNING;
        } else if (a.level == AlarmLevel::CAUTION &&
                   levelForThis != AlarmLevel::WARNING) {
            levelForThis = AlarmLevel::CAUTION;
        } else if (a.level == AlarmLevel::INFO &&
                   levelForThis == AlarmLevel::NONE) {
            levelForThis = AlarmLevel::INFO;
        }
    }

    switch (levelForThis) {
    case AlarmLevel::WARNING:
        color = Qt::red;
        break;
    case AlarmLevel::CAUTION:
        color = QColor(255, 191, 0); // 琥珀
        break;
    case AlarmLevel::INFO:
    case AlarmLevel::NONE:
    default:
        color = Qt::white;
        break;
    }
    return color;
}

// ---------- UI 刷新 ----------

void MainWindow::updateDisplays()
{
    auto avgN = [](const EngineSensors &s, double fallback) -> double {
        double sum = 0; int cnt = 0;
        if (s.N1_valid) { sum += s.N1; ++cnt; }
        if (s.N2_valid) { sum += s.N2; ++cnt; }
        if (cnt == 0) return fallback;
        return sum / cnt;
    };

    double nL = avgN(sim.left.sensors, sim.left.trueState.N);
    double nR = avgN(sim.right.sensors, sim.right.trueState.N);
    double n1L = nL / RATED_N * 100.0;
    double n1R = nR / RATED_N * 100.0;

    auto avgT = [](const EngineSensors &s) -> double {
        double sum = 0; int cnt = 0;
        if (s.T1_valid) { sum += s.T1; ++cnt; }
        if (s.T2_valid) { sum += s.T2; ++cnt; }
        if (cnt == 0) return INIT_TEMP;
        return sum / cnt;
    };

    double egtL = avgT(sim.left.sensors);
    double egtR = avgT(sim.right.sensors);

    ui->gaugeN1L->setInvalid(invalidForGauge("L_N"));
    ui->gaugeN1R->setInvalid(invalidForGauge("R_N"));
    ui->gaugeEGTL->setInvalid(invalidForGauge("L_T"));
    ui->gaugeEGTR->setInvalid(invalidForGauge("R_T"));

    ui->gaugeN1L->setColor(colorForAlarm("L_N"));
    ui->gaugeN1R->setColor(colorForAlarm("R_N"));
    ui->gaugeEGTL->setColor(colorForAlarm("L_T"));
    ui->gaugeEGTR->setColor(colorForAlarm("R_T"));

    ui->gaugeN1L->setValue(n1L);
    ui->gaugeN1R->setValue(n1R);
    ui->gaugeEGTL->setValue(egtL);
    ui->gaugeEGTR->setValue(egtR);

    // 燃油
    auto levelForTypes = [&](std::initializer_list<AlarmType> types) {
        AlarmLevel level = AlarmLevel::NONE;
        for (const auto &a : sim.alarms.activeAlarms) {
            if (std::find(types.begin(), types.end(), a.type) == types.end())
                continue;
            if (a.level == AlarmLevel::WARNING)
                return AlarmLevel::WARNING;
            if (a.level == AlarmLevel::CAUTION)
                level = AlarmLevel::CAUTION;
        }
        return level;
    };

    auto colorForLevel = [](AlarmLevel level) -> QString {
        switch (level) {
        case AlarmLevel::WARNING: return "#FF0000";
        case AlarmLevel::CAUTION: return "#FFBF00";
        case AlarmLevel::INFO:
        case AlarmLevel::NONE:
        default:
            return "#FFFFFF";
        }
    };

    AlarmLevel fuelQtyLevel = levelForTypes({AlarmType::LOW_FUEL,
                                             AlarmType::FUEL_QTY_FAIL});
    AlarmLevel fuelFlowLevel = levelForTypes({AlarmType::FUEL_FLOW_HIGH});

    if (sim.fuel.sensors.C_valid) {
        ui->lblFuelQty->setText(QString::number(sim.fuel.sensors.C, 'f', 0));
    } else {
        ui->lblFuelQty->setText("--");
    }
    ui->lblFuelQty->setStyleSheet(QString("color: %1;").arg(colorForLevel(fuelQtyLevel)));

    if (sim.fuel.sensors.V_valid) {
        ui->lblFuelFlow->setText(QString::number(sim.fuel.sensors.V, 'f', 1));
    } else {
        ui->lblFuelFlow->setText("--");
    }
    ui->lblFuelFlow->setStyleSheet(QString("color: %1;").arg(colorForLevel(fuelFlowLevel)));

    // START / RUN 状态灯
    auto setLit = [](QLabel *lbl, bool lit) {
        if (lit)
            lbl->setStyleSheet("background-color: rgb(0,200,0); color: black;");
        else
            lbl->setStyleSheet("background-color: rgb(40,40,40); color: white;");
    };

    bool starting = (sim.left.trueState.phase == EnginePhase::STARTING_LINEAR ||
                     sim.left.trueState.phase == EnginePhase::STARTING_LOG   ||
                     sim.right.trueState.phase == EnginePhase::STARTING_LINEAR ||
                     sim.right.trueState.phase == EnginePhase::STARTING_LOG);
    bool inStable = (sim.left.trueState.phase == EnginePhase::STABLE ||
                     sim.right.trueState.phase == EnginePhase::STABLE);
    bool nAbove95 = (n1L >= 95.0 && n1R >= 95.0 &&
                     !invalidForGauge("L_N") && !invalidForGauge("R_N"));

    setLit(ui->lblStartStatus, starting);
    setLit(ui->lblRunStatus, inStable && nAbove95);

    // 告警文本
    QString html;
    for (const auto &a : sim.alarms.activeAlarms) {
        QString color;
        switch (a.level) {
        case AlarmLevel::WARNING: color = "#FF0000"; break;
        case AlarmLevel::CAUTION: color = "#FFBF00"; break;
        case AlarmLevel::INFO:    color = "#FFFFFF"; break;
        default:                  color = "#FFFFFF"; break;
        }
        html += QString("<font color=\"%1\">%2</font><br>")
                    .arg(color)
                    .arg(QString::fromStdString(a.message));
    }
    ui->txtAlarms->setHtml(html);
}
