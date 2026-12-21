# ESP32-S3 Monitor

Qt 6/C++17 上位机与 ESP-IDF 固件组成的 ESP32-S3 状态监测项目。通信帧为两字节网络序长度头加 UTF-8 JSON。

## 构建 Qt 上位机

```powershell
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=D:/Qt6/6.10.1/mingw_64
cmake --build build
```

也可用 Qt Creator 直接打开根目录 `CMakeLists.txt`。应用目标名为 `ESP32S3Monitor`。

### Qt 历史数据

上位机启动时会在 Qt 的 `AppLocalDataLocation` 目录创建 `monitor.sqlite`，启动后状态栏会短暂显示完整路径。数据库包含：

- `status_samples`：每个有效状态帧的接收时间（UTC）、设备 ID、CPU/内存等解析字段以及原始 JSON。
- `device_logs`：设备发来的日志级别、标签、内容和接收时间。
- `device_events`：串口连接、断开、告警出现及解除等事件。

数据库只归档收到的状态帧，不把本地离线判定当作设备上报。Qt 构建需包含 `Sql` 模块，运行时需能加载 `QSQLITE` 驱动。可以用 `ctest --test-dir build --output-on-failure` 运行协议和数据库测试；若使用 Qt Creator 的构建目录，把 `build` 换成实际目录。

`DeviceManager` 负责初始化数据库并将状态帧、日志帧和告警事件交给对应 DAO。数据库连接和建表由 `DatabaseManager` 负责；`StatusSampleDao`、`DeviceLogDao`、`DeviceEventDao` 分别负责三张表的写入。三个 DAO 共用同一个连接名，不长期持有 `QSqlDatabase` 句柄。`MainWindow` 只显示数据库路径或错误信息。

## 构建并烧录 ESP32-S3 固件（ESP-IDF 6.0.2）

先进入已初始化的 ESP-IDF 终端：

```powershell
cd firmware
idf.py set-target esp32s3
idf.py build
idf.py -p COM4 flash monitor
```

把 `COM4` 替换为开发板实际串口。`flash` 会在需要时自动构建，因此日常也可以直接执行 `idf.py -p COM4 flash monitor`。退出串口监视器使用 `Ctrl+]`。

默认遥测串口为 UART1、115200 baud、TX GPIO17、RX GPIO18，可在 `firmware/components/app_config/include/app_config.h` 修改。设备每秒上报一次状态。请根据开发板原理图确认 USB-UART 实际连接的 UART 与 GPIO；烧录端口由 `-p COMx` 指定，两者不是同一个概念。

固件使用 C++17 模块组织，但仍调用 ESP-IDF 的 C API。`main.cpp` 中的入口声明为 `extern "C" void app_main()`，因此能够被 ESP-IDF 启动代码正确链接，生成的 bootloader、partition table 和 application `.bin` 与 C 工程使用相同的烧录流程。

如果曾出现 `The component 'json' could not be found`，请先同步最新工程文件，再在 ESP-IDF 6.0.2 终端中清理旧的配置缓存：

```powershell
cd firmware
idf.py fullclean
idf.py set-target esp32s3
idf.py build
```

当前工程不再依赖 ESP-IDF 6.0 已移除的内置 `json` 组件，因此无需执行 `idf.py add-dependency`。

## 协议

协议及示例见 [protocol/protocol.md](protocol/protocol.md)。
