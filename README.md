# ESP32-S3 Monitor · HTTPS OTA

**中文** · `feature/ota` 在 ESP32-S3 双屏传感器终端和 Qt 串口监控的基础上，加入 Wi-Fi、SNTP 和菜单驱动的 HTTPS 固件升级。Qt 用于采集与归档数据；开发板通过 Wi-Fi 直接从 HTTPS 服务器读取固件。

**English** · This branch adds Wi-Fi, SNTP and user-confirmed HTTPS updates to the dual-display sensor terminal. The Qt application records serial telemetry. The ESP32-S3 downloads firmware directly from an HTTPS server.

## 菜单升级 · Updating from the LCD

1. 在主菜单用 K3/K1 选中 **OTA UPDATE**，按 K2 检查版本。开机只执行适用的首次启动自检。Select **OTA UPDATE** with K3/K1 and press K2 to check; update checks are user initiated.
2. 发现同项目、更高数字版本的固件时，LCD 显示可用版本。K0 取消，K2 确认。安装前设备重新连接并核对镜像标识。Review the offered version, then cancel with K0 or install with K2. The device rechecks the offered image before writing.
3. 保持供电直到重启。首次启动待确认的新版会测试 AP3216C；成功后确认镜像，失败时请求回到之前可启动的分区。Keep power connected through reboot. A pending image checks the sensor and is confirmed on success; a failed check requests rollback to the previous bootable image.

## 首次配置 · First-time setup

- 在 `firmware_c/components/communication/WIFI/include/wifi_setting.h` 本地定义字符串宏 `DEFAULT_SSID` 和 `DEFAULT_PWD`。Create this local header with your access point credentials.
- 在 [OTA 服务](firmware_c/components/communication/OTA/src/ota_service.c) 设置固件的 HTTPS URL，并在 [证书目录](firmware_c/components/communication/OTA/certs/) 放入与服务器相匹配的信任证书 `server_cert.pem`。服务器私钥留在服务器端。Set the firmware URL and embedded trust certificate for your server. Ensure the certificate covers the URL hostname or IP.
- **全新构建需调整配置。** 本分支提交的 `sdkconfig.defaults` 仍选择 2 MB，实际 [分区表](firmware_c/partitions.csv) 有两个 4 MiB 应用槽。在下方 menuconfig 步骤中为项目使用的 16 MB 板选择 16 MB Flash、自定义 `partitions.csv`，并启用 `BOOTLOADER_APP_ROLLBACK_ENABLE`。For a clean build, select 16 MB flash on the intended board, the custom partition table and app rollback. Flash the bootloader, table and baseline application together over USB on first deployment.
- 构建待发布版本时，在 [固件 CMake 配置](firmware_c/CMakeLists.txt) 提高数字 `PROJECT_VER`，将生成的 `build/esp32s3_monitor_c.bin` 作为 URL 对应的文件提供下载。For each release, increase the numeric application version and serve the resulting application binary. The device waits for network connectivity and time synchronization before the HTTPS request.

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
idf.py menuconfig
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
