# ESP32-S3 Monitor

**中文** · `main` 是串口监控基线。ESP32-S3 运行 C 编写的 ESP-IDF 固件，通过 UART 向 Qt 6 上位机上报 CPU、内存等状态。LCD 菜单可查看红外/BLE 接收数据和 AP3216C 读数，OLED 显示独立状态信息。板上菜单使用 K3 上移、K1 下移、K2 确认、K0 返回。

**English** · This branch pairs C firmware on an ESP32-S3 with a Qt 6/C++17 desktop monitor. UART carries telemetry and commands. The LCD exposes IR/BLE activity and AP3216C sensor readings, while the OLED provides a separate status display. Use K3/K1 to navigate, K2 to select and K0 to go back.

本分支使用单个 factory 应用分区，图片位于独立的 FAT 分区；更新应用使用串口烧录。The baseline ships one factory application and a separate FAT image partition. Install firmware updates over the programming port.

## 构建与运行 · Build and run

### Qt 上位机 · Desktop monitor

用 Qt Creator 打开根目录的 `CMakeLists.txt`，选择 Qt 6 桌面 Kit。也可以在兼容该 Kit 的终端中执行以下命令，把 Qt 安装路径换成本机路径。
Open the root CMake project in Qt Creator, or run the following with a compiler matching your Qt kit. Replace the example Qt path.

```powershell
cmake -S . -B build-qt -G Ninja -DCMAKE_PREFIX_PATH="D:/Qt/6.10.1/mingw_64" -DBUILD_TESTING=ON
cmake --build build-qt
ctest --test-dir build-qt --output-on-failure
```

应用目标为 `ESP32S3Monitor`。需要 Qt Core、Widgets、Sql 和运行时 QSQLITE 驱动。Windows 支持 Qt SerialPort 或项目内的原生串口后端，其他平台需要 Qt SerialPort。
Build the `ESP32S3Monitor` target with Qt Core, Widgets and Sql. Install the QSQLITE driver for recording. Windows can use the native serial backend when Qt SerialPort is unavailable.

### 开发板 · Firmware

在已初始化的 ESP-IDF 6.0.2 终端执行，按实际端口替换 `COM4`。固件的 CMake 工程位于 `firmware_c`。
Run these commands in an ESP-IDF 6.0.2 shell. Substitute the board’s programming port.

```powershell
cd firmware_c
idf.py build
idf.py -p COM4 flash
```

Qt 连接板上的 USB–UART 桥，使用 UART0、115200 baud（TX GPIO43、RX GPIO44）。使用 Qt 时先关闭占用同一串口的 monitor。查看固件控制台日志时，选择原生 USB Serial/JTAG 的端口执行 `idf.py -p <port> monitor`。
Connect Qt to the USB–UART bridge at 115200 baud. Close any monitor holding that port. Firmware console logs use the separate USB Serial/JTAG port.

## 数据与源码 · Data and source

- [串口协议 · Serial protocol](protocol/protocol.md) — 两字节大端长度头，后接 UTF-8 JSON。Each packet carries a two-byte big-endian payload length followed by UTF-8 JSON.
- [固件 · Firmware](firmware_c/) — 板级驱动、FreeRTOS 服务和双屏 UI。Board drivers, FreeRTOS services and LCD/OLED presentation.
- [桌面端 · Desktop](pc-monitor/) — Qt 接收状态帧和日志帧，在本机应用数据目录的 `monitor.sqlite` 中保存采样、日志和设备事件。Qt records samples, logs and device events in SQLite. The application reports the database path on startup.
- [旧版首页 · Archived README](README_OLD.md)
