# Engine Monitor Simulation

Qt Widgets application that simulates a twin-engine EICAS-style monitor. The sim runs at 5 ms steps, generates sensor data, displays gauges and numeric readouts, and logs CSV + alarm history.

## Quickstart

### Build & Run

本项目依赖以下环境：
- CMake >= 3.21
- C++17 编译器（clang++ / g++ / MSVC）
- Qt6


Build:

```
mkdir -p build
cmake -S . -B build
cmake --build build
```

Run:

```
./build/engine_monitor
```

### Windows

推荐使用 Visual Studio 2022，确保已安装并正确配置：
- Visual Studio 2022（包含 “Desktop development with C++” 工作负载）
- [Qt 6.x for MSVC 2022 64-bit](https://doc.qt.io/qt-6/get-and-install-qt.html)
- [Qt VS Tools](https://doc.qt.io/qtvstools/qtvstools-how-to-install.html)
- CMake 3.21+，通常在安装 Visual Studio 2022 时包含。

打开 Visual Studio 2022 后，选择“打开文件夹（Open Folder）”并指定本项目根目录。

若 Qt VS Tools 插件配置正确，Visual Studio 将自动检测并加载项目的 CMake 配置文件。此时只需点击上方的“生成并运行”（Build and Run）按钮，即可直接编译并启动项目。


本项目已在 Windows 11 24H2（x64） + Visual Studio 2022 + Qt 6.10.0 + Qt Visual Studio Tools、macOS（Qt 6.9.3 + Visual Studio Code + CMake 4.1.2） 以及 Ubuntu（Qt 6.6.3） 等环境下成功编译通过。


## Outputs

Each run creates two files in the working directory:

- `engine_data_YYYYMMDD_HHMMSS.csv` (time + all generated data)
- `engine_alarm_YYYYMMDD_HHMMSS.log` (alarm text, 5 s de-dup)

## Fault Injection

Sensor faults:
1) Single N1 sensor fail (left)
2) Single engine N1 fail (left)
3) Single EGT sensor fail (left)
4) Single engine EGT fail (left)
5) Both-engine N1 sensor fail
6) Both-engine EGT sensor fail

Fuel faults:
7) Low fuel (< 1000)
8) Fuel quantity sensor fail
9) Fuel flow high (> 50)

Speed faults:
10) Overspeed 1 (left)
11) Overspeed 2 (left)

Temperature faults:
12) Over-temp start 1 (left)
13) Over-temp start 2 (left)
14) Over-temp stable 1 (left)
15) Over-temp stable 2 (left)
