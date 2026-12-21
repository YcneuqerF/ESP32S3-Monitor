# ESP32-S3 + Qt 状态监测项目架构设计

## 1. 项目目标

本项目目标是使用 **Qt 6 + C++17 + CMake** 编写一个 PC 端状态监测工具，通过 **USB-UART** 与 ESP32-S3 开发板通信。

ESP32-S3 负责：

- 执行业务任务
- 采集自身运行状态
- 周期性生成状态快照
- 通过 UART 上报状态
- 接收 PC 端控制命令并返回 ACK

Qt 上位机负责：

- 串口连接与收发
- 协议解析
- 设备状态管理
- UI 实时展示
- 报警判断
- 后续扩展 SQLite 历史数据和曲线

整体目标不是做一个“串口数据显示 Demo”，而是构建一个可继续扩展为：

- Telemetry
- Debug
- Device Monitoring
- Remote Control

的设备监控框架。

---

# 2. 总体架构

```text
┌──────────────────── ESP32-S3 ────────────────────┐
│                                                  │
│  BusinessTask                                    │
│      │                                           │
│      ├── 正常业务逻辑                            │
│      │                                           │
│  SensorTask                                      │
│      ├── 温度                                    │
│      ├── ADC                                     │
│      └── 外部传感器                              │
│                                                  │
│  MonitorTask                                     │
│      ├── CPU                                     │
│      ├── Heap                                    │
│      ├── Uptime                                  │
│      ├── Reset                                   │
│      └── Watchdog                                │
│              │                                   │
│              ▼                                   │
│        DeviceStatus                              │
│              │                                   │
│              ▼                                   │
│          Tx Queue                                │
│              │                                   │
│              ▼                                   │
│          UartTask                                │
│              │                                   │
└──────────────┼───────────────────────────────────┘
               │
           USB-UART
               │
               ▼
┌──────────────────── Qt PC ───────────────────────┐
│                                                  │
│         SerialManager                            │
│              │                                   │
│              ▼                                   │
│         ProtocolParser                           │
│              │                                   │
│              ▼                                   │
│          DeviceSession                           │
│              │                                   │
│              ▼                                   │
│          DeviceManager                           │
│           │          │                           │
│           ▼          ▼                           │
│      MonitorUI    AlarmManager                   │
│                      │                           │
│                      ▼                           │
│                   SQLite                         │
│                                                  │
└──────────────────────────────────────────────────┘
```

核心思想：

1. ESP32-S3 的业务逻辑、状态采集和 UART 发送相互独立。
2. Qt 端的串口层、协议层、设备状态层和 UI 层相互独立。
3. 状态监控应是低侵入、低优先级、异步执行的后台任务。

---

# 3. ESP32-S3 能否边监控边做其他工作？

可以。

ESP32-S3 使用双核 Xtensa LX7 处理器，并且 UART 由硬件控制器完成数据发送。状态上报通常只占用很少的 CPU 时间。

建议采用 FreeRTOS 多任务模型：

```text
高优先级
  ↑
  │ 实时控制 / 核心业务
  │ 通信处理
  │ 传感器采集
  │
  │ 状态监测
  ↓
低优先级
```

推荐拆成：

```text
BusinessTask
MonitorTask
TelemetryTask
UartTask
```

例如：

```cpp
void monitorTask(void *arg)
{
    while (true)
    {
        DeviceStatus status = SystemMonitor::collect();

        TelemetryService::publish(status);

        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
```

不要把 UART 上报写成阻塞主业务的形式。

---

# 4. 推荐监测指标

## 4.1 V1.0 推荐指标

第一版建议只实现以下指标：

| 模块 | 指标 |
|---|---|
| Device | 在线状态 |
| Device | Uptime |
| Device | Firmware Version |
| CPU | CPU0 Load |
| CPU | CPU1 Load |
| Memory | Free Heap |
| Memory | Minimum Free Heap |
| Sensor | Chip Temperature |
| Wi-Fi | RSSI |
| System | Reset Reason |

---

## 4.2 CPU 状态

建议监测：

```text
CPU0 Load
CPU1 Load
CPU Frequency
Task Count
Idle %
```

注意：

CPU Load 通常不是直接读某个硬件寄存器，而是在 ESP-IDF / FreeRTOS 软件层统计得到。

---

## 4.3 内存状态

建议监测：

```text
Free Heap
Minimum Free Heap
Largest Free Block
Internal RAM Free
PSRAM Free
Heap Fragmentation
```

其中非常值得关注的是：

```text
minimum_free_heap
```

因为它能够反映历史最低内存余量，适合辅助发现内存泄漏问题。

---

## 4.4 温度

ESP32-S3 集成片上温度传感器，可以用来反映芯片内部温度变化。

需要注意：

- 它不等价于环境温度计
- 会受到 CPU 负载、时钟频率和 IO 工作情况影响
- 更适合用于判断芯片是否持续升温或进入异常热状态

---

## 4.5 Reset / Watchdog

这一组指标很值得做，因为它可以把项目从“仪表盘”提升到“设备诊断工具”。

建议：

```text
Last Reset Reason
Reset Count
Brownout Count
Watchdog Count
Crash Count
```

例如：

```text
Last reset:
WATCHDOG_RESET

Reset count:
3

Previous uptime:
02:17:36
```

---

## 4.6 Wi-Fi / 网络状态

如果后续设备使用 Wi-Fi，可以继续增加：

```text
WiFi Connected
SSID
RSSI
IP Address
TX Bytes
RX Bytes
TX Packets
RX Packets
Reconnect Count
RTT
```

这样可以区分：

- ESP32 本身卡死
- 网络断线
- 信号质量差
- 上位机通信异常

---

## 4.7 电源与低功耗状态

ESP32-S3 支持：

```text
Active
Modem-sleep
Light-sleep
Deep-sleep
```

后续可以监测：

```text
Power Mode
Sleep Count
Total Sleep Time
Wakeup Count
Wakeup Reason
```

---

## 4.8 ADC / 电源电压

ESP32-S3 提供 SAR ADC。

如果开发板硬件支持，可以通过分压电路检测：

```text
3.3 V Rail
5 V Rail
Battery
External Sensor
```

注意：

ESP32-S3 并不会自动知道自己的 3.3 V 电源电压。

如果要测供电电压，需要：

```text
电源
 ↓
电阻分压
 ↓
ADC GPIO
 ↓
ESP32-S3
```

---

# 5. 推荐项目目录结构

```text
ESP32S3-Monitor/
│
├── firmware/
│   ├── CMakeLists.txt
│   ├── sdkconfig
│   ├── sdkconfig.defaults
│   │
│   ├── main/
│   │   ├── CMakeLists.txt
│   │   ├── main.cpp
│   │   └── app_config.h
│   │
│   └── components/
│       │
│       ├── monitor/
│       │   ├── CMakeLists.txt
│       │   ├── include/
│       │   │   ├── device_status.h
│       │   │   └── system_monitor.h
│       │   └── src/
│       │       └── system_monitor.cpp
│       │
│       ├── telemetry/
│       │   ├── CMakeLists.txt
│       │   ├── include/
│       │   │   └── telemetry_service.h
│       │   └── src/
│       │       └── telemetry_service.cpp
│       │
│       ├── uart/
│       │   ├── CMakeLists.txt
│       │   ├── include/
│       │   │   └── uart_service.h
│       │   └── src/
│       │       └── uart_service.cpp
│       │
│       └── protocol/
│           ├── CMakeLists.txt
│           ├── include/
│           │   ├── protocol.h
│           │   └── protocol_encoder.h
│           └── src/
│               └── protocol_encoder.cpp
│
├── pc-monitor/
│   ├── CMakeLists.txt
│   │
│   └── src/
│       │
│       ├── main.cpp
│       │
│       ├── app/
│       │   ├── MainWindow.cpp
│       │   └── MainWindow.h
│       │
│       ├── communication/
│       │   ├── SerialManager.cpp
│       │   └── SerialManager.h
│       │
│       ├── protocol/
│       │   ├── ProtocolParser.cpp
│       │   └── ProtocolParser.h
│       │
│       ├── device/
│       │   ├── DeviceStatus.h
│       │   ├── DeviceSession.cpp
│       │   ├── DeviceSession.h
│       │   ├── DeviceManager.cpp
│       │   └── DeviceManager.h
│       │
│       ├── alarm/
│       │   ├── AlarmManager.cpp
│       │   └── AlarmManager.h
│       │
│       └── ui/
│           ├── DevicePanel.cpp
│           ├── DevicePanel.h
│           ├── DevicePanel.ui
│           ├── SystemPanel.cpp
│           └── SystemPanel.h
│
├── protocol/
│   └── protocol.md
│
├── docs/
│   └── architecture.md
│
├── README.md
└── .gitignore
```

---

# 6. ESP32-S3 固件 CMake

ESP-IDF 本身使用 CMake 构建。

## 6.1 firmware/CMakeLists.txt

```cmake
cmake_minimum_required(VERSION 3.16)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)

project(esp32s3_monitor)
```

---

## 6.2 main/CMakeLists.txt

```cmake
idf_component_register(
    SRCS
        "main.cpp"

    INCLUDE_DIRS
        "."

    REQUIRES
        monitor
        telemetry
        uart
        protocol
)
```

---

# 7. ESP32-S3 main 模块

`main` 不负责具体业务实现，只负责：

```text
初始化
 ↓
创建模块
 ↓
启动任务
```

例如：

```cpp
#include "system_monitor.h"
#include "uart_service.h"
#include "telemetry_service.h"

extern "C" void app_main()
{
    UartService::init();

    SystemMonitor::init();

    TelemetryService::init();

    // 后续：
    // BusinessService::init();
}
```

尽量不要让 `app_main()` 演变成一个巨大的业务函数。

---

# 8. DeviceStatus

建议将设备状态定义为纯数据结构。

```cpp
#pragma once

#include <stdint.h>

struct CpuStatus
{
    float core0Load{0};
    float core1Load{0};

    uint32_t frequencyMHz{0};
};

struct MemoryStatus
{
    uint32_t freeHeap{0};
    uint32_t minimumFreeHeap{0};

    uint32_t freePsram{0};
};

struct WifiStatus
{
    bool connected{false};

    int rssi{0};
};

struct DeviceStatus
{
    uint64_t uptimeMs{0};

    float temperature{0};

    CpuStatus cpu;
    MemoryStatus memory;
    WifiStatus wifi;

    uint32_t resetReason{0};

    uint32_t watchdogCount{0};
};
```

重要原则：

> `DeviceStatus` 只描述数据，不负责采集，不负责 UART，不负责 JSON。

---

# 9. SystemMonitor

`SystemMonitor` 只负责采集 ESP32-S3 当前状态。

```cpp
class SystemMonitor
{
public:

    static void init();

    static DeviceStatus collect();

private:

    static float readTemperature();

    static void readCpuStatus(DeviceStatus& status);

    static void readMemoryStatus(DeviceStatus& status);

    static void readResetStatus(DeviceStatus& status);
};
```

逻辑：

```text
ESP32 内部状态
       ↓
SystemMonitor
       ↓
DeviceStatus
```

---

# 10. TelemetryService

`TelemetryService` 负责决定：

> 哪些状态需要上报，以及什么时候上报。

它不负责实际采集硬件。

```cpp
class TelemetryService
{
public:

    static void init();

    static void publish(
        const DeviceStatus& status
    );

private:

    static void task(void* arg);
};
```

推荐结构：

```text
SystemMonitor
      │
      │ DeviceStatus
      ▼
TelemetryService
      │
      ▼
Queue
      │
      ▼
ProtocolEncoder
      │
      ▼
UART
```

---

# 11. FreeRTOS Queue

不建议让 MonitorTask 直接调用 UART。

推荐：

```text
MonitorTask
    │
    │ DeviceStatus
    ▼
FreeRTOS Queue
    │
    ▼
UartTask
```

MonitorTask：

```cpp
xQueueSend(
    telemetryQueue,
    &status,
    0
);
```

UartTask：

```cpp
void uartTask(void*)
{
    DeviceStatus status;

    while (true)
    {
        if (xQueueReceive(
                telemetryQueue,
                &status,
                portMAX_DELAY))
        {
            auto packet =
                ProtocolEncoder::encode(status);

            UartService::send(
                packet.data(),
                packet.size()
            );
        }
    }
}
```

这样状态采集任务不会被串口发送阻塞。

---

# 12. UartService

统一封装 UART。

```cpp
class UartService
{
public:

    static void init();

    static bool send(
        const uint8_t* data,
        size_t length
    );
};
```

这样上层模块完全不需要知道：

- UART FIFO
- UART 中断
- 波特率
- DMA
- UART 端口编号

以后换成 USB CDC / TCP，也不会影响监控层。

---

# 13. 通信协议

推荐继续使用：

```text
2 Byte Length
+
JSON Payload
```

帧结构：

```text
┌─────────────┬────────────────────────┐
│ payloadSize │ JSON payload           │
│   uint16    │                        │
└─────────────┴────────────────────────┘
```

建议：

- 长度字段使用网络字节序
- JSON 负责可读性和扩展性
- 协议头只负责解决粘包/半包问题

---

# 14. 状态包示例

```json
{
    "type": "status",
    "device": "ESP32S3-001",

    "uptime": 128348,

    "cpu": {
        "core0": 32.7,
        "core1": 18.4,
        "freq": 240
    },

    "memory": {
        "heapFree": 213432,
        "heapMinimum": 189212
    },

    "temperature": 46.5,

    "wifi": {
        "connected": true,
        "rssi": -52
    },

    "resetReason": 1
}
```

---

# 15. ProtocolEncoder

```cpp
class ProtocolEncoder
{
public:

    static std::vector<uint8_t>
    encode(const DeviceStatus& status);
};
```

工作流程：

```text
DeviceStatus
      ↓
JSON
      ↓
JSON size
      ↓
uint16 header
      ↓
packet
```

---

# 16. Qt PC 端总体结构

```text
SerialManager
      ↓
ProtocolParser
      ↓
DeviceSession
      ↓
DeviceManager
      ↓
UI
```

这条链建议从第一版就坚持。

---

# 17. Qt CMake

`pc-monitor/CMakeLists.txt`：

```cmake
cmake_minimum_required(VERSION 3.21)

project(
    ESP32S3Monitor
    VERSION 1.0
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(
    Qt6 REQUIRED COMPONENTS
    Core
    Widgets
    SerialPort
)

qt_standard_project_setup()

qt_add_executable(
    ESP32S3Monitor

    src/main.cpp

    src/app/MainWindow.cpp
    src/app/MainWindow.h

    src/communication/SerialManager.cpp
    src/communication/SerialManager.h

    src/protocol/ProtocolParser.cpp
    src/protocol/ProtocolParser.h

    src/device/DeviceSession.cpp
    src/device/DeviceSession.h

    src/device/DeviceManager.cpp
    src/device/DeviceManager.h

    src/device/DeviceStatus.h

    src/alarm/AlarmManager.cpp
    src/alarm/AlarmManager.h

    src/ui/DevicePanel.cpp
    src/ui/DevicePanel.h
    src/ui/DevicePanel.ui
)

target_link_libraries(
    ESP32S3Monitor
    PRIVATE
    Qt6::Core
    Qt6::Widgets
    Qt6::SerialPort
)
```

技术栈：

```text
Qt6
+
C++17
+
CMake
+
QSerialPort
```

---

# 18. SerialManager

`SerialManager` 专门负责串口。

```cpp
class SerialManager : public QObject
{
    Q_OBJECT

public:

    explicit SerialManager(QObject* parent = nullptr);

    bool open(
        const QString& portName,
        qint32 baudRate
    );

    void close();

    bool send(
        const QByteArray& data
    );

signals:

    void dataReceived(
        const QByteArray& data
    );

    void connected();

    void disconnected();

    void errorOccurred(
        QString message
    );

private slots:

    void onReadyRead();

private:

    QSerialPort* serial_;
};
```

`readyRead()` 只负责：

```cpp
void SerialManager::onReadyRead()
{
    auto data = serial_->readAll();

    emit dataReceived(data);
}
```

不要在这里做：

```text
JSON 解析
UI 更新
SQLite 写入
报警判断
```

---

# 19. ProtocolParser

UART 可能出现：

```text
半包
粘包
```

所以 Parser 必须维护接收缓存。

```cpp
class ProtocolParser : public QObject
{
    Q_OBJECT

public:

    void appendData(
        const QByteArray& data
    );

signals:

    void packetReceived(
        const QByteArray& payload
    );

private:

    QByteArray buffer_;
};
```

工作流程：

```text
SerialManager
     ↓
appendData()
     ↓
buffer
     ↓
header 是否完整？
     ↓
payload 是否完整？
     ↓
emit packetReceived()
```

---

# 20. Qt DeviceStatus

Qt 端也定义自己的状态数据结构：

```cpp
struct DeviceStatus
{
    QString deviceId;

    bool online{false};

    qint64 uptimeMs{0};

    double temperature{0};

    double cpu0Load{0};
    double cpu1Load{0};

    int cpuFrequencyMHz{0};

    quint32 freeHeap{0};
    quint32 minimumFreeHeap{0};

    int wifiRssi{0};

    QString resetReason;
};
```

不建议：

```text
ESP32 struct
    ↓ memcpy
UART
    ↓
Qt reinterpret_cast
```

因为会涉及：

- 字节序
- 结构体对齐
- ABI
- 字段扩展

JSON 更适合当前项目阶段。

---

# 21. DeviceSession

`DeviceSession` 可以理解成：

> Qt 端眼中的一台 ESP32-S3。

```cpp
class DeviceSession : public QObject
{
    Q_OBJECT

public:

    explicit DeviceSession(
        QObject* parent = nullptr
    );

    const DeviceStatus&
    status() const;

signals:

    void statusUpdated(
        DeviceStatus status
    );

    void onlineChanged(
        bool online
    );

private slots:

    void onPacketReceived(
        QByteArray payload
    );

private:

    DeviceStatus status_;
};
```

流程：

```text
ProtocolParser
      │
      │ status JSON
      ▼
DeviceSession
      │
      ▼
DeviceStatus
```

---

# 22. DeviceManager

第一版即使只有一块 ESP32，也建议保留 `DeviceManager`。

```cpp
class DeviceManager : public QObject
{
    Q_OBJECT

public:

    explicit DeviceManager(QObject* parent = nullptr);

    void start();

    DeviceSession* device();

private:

    SerialManager* serial_;
    ProtocolParser* parser_;
    DeviceSession* session_;
};
```

以后多设备可以自然演化为：

```cpp
QHash<QString, DeviceSession*> devices_;
```

---

# 23. MainWindow 的职责

MainWindow 建议只负责：

```text
界面组装
+
信号槽连接
```

例如：

```cpp
MainWindow::MainWindow(...)
{
    manager_ = new DeviceManager(this);

    connect(
        manager_->device(),
        &DeviceSession::statusUpdated,
        ui_->devicePanel,
        &DevicePanel::updateStatus
    );
}
```

MainWindow 不应承担：

- 串口解析
- JSON 解析
- 报警判断
- 数据库操作
- 状态采集

---

# 24. DevicePanel

UI 组件只负责显示：

```cpp
void DevicePanel::updateStatus(
    const DeviceStatus& status)
{
    ui->temperatureLabel->setText(
        QString::number(status.temperature)
    );

    ui->heapLabel->setText(
        QString::number(status.freeHeap)
    );
}
```

核心原则：

```text
DevicePanel
不知道串口是 COM3 还是 COM7。
```

---

# 25. 双向通信

系统不应该只支持 ESP32 单向上报。

Qt 也可以主动发命令。

例如：

```json
{
    "cmd": "get_status"
}
```

ESP32 返回：

```json
{
    "type": "status",
    "data": {
    }
}
```

Qt 设置状态上报周期：

```json
{
    "cmd": "set_report_interval",
    "interval": 500
}
```

ESP32：

```json
{
    "type": "ack",
    "result": "ok"
}
```

形成：

```text
             USB-UART

Qt                          ESP32-S3
 │                             │
 │──── GET_STATUS ────────────→│
 │                             │
 │←──── STATUS ────────────────│
 │                             │
 │──── SET_INTERVAL ──────────→│
 │                             │
 │←──── ACK ───────────────────│
```

---

# 26. 推荐上报频率

不建议所有状态都高频全量发送。

可以分成：

| 类型 | 示例 | 推荐频率 |
|---|---|---|
| 快状态 | CPU、RAM | 500 ms ～ 1 s |
| 慢状态 | 温度、RSSI | 1 ～ 5 s |
| 事件 | Reset、Watchdog、Error | 事件发生时立即上报 |

---

# 27. V1 → V6 演进路线

## V1：基础状态监控

实现：

```text
USB-UART
ESP32 周期上报
Qt 实时显示
```

指标：

```text
Online
Uptime
CPU
Heap
Temperature
Reset Reason
```

暂时不加数据库。

---

## V2：历史曲线

加入：

```text
Temperature Curve
Heap Curve
CPU Curve
```

---

## V3：报警系统

增加：

```text
AlarmManager
```

例如：

```text
Warning
Critical
```

阈值属于应用策略，需要结合具体开发板和工作场景设定。

---

## V4：远程控制

增加：

```text
restart
set GPIO
set sampling rate
request status
```

---

## V5：多设备支持

演化成：

```text
ESP32-S3 #1
ESP32-S3 #2
ESP32-S3 #3

        ↓

DeviceManager
    │
    ├─ DeviceSession #1
    ├─ DeviceSession #2
    └─ DeviceSession #3
```

---

## V6：完整设备调试平台

最终可以形成：

```text
Telemetry
+
Alarm
+
History
+
Remote Control
+
Multi-device
+
SQLite
+
Protocol Debug
```

---

# 28. 最终类关系

```text
ESP32-S3
=================================================

app_main
   │
   ├──── BusinessTask
   │
   ├──── SystemMonitor
   │          │
   │          ▼
   │     DeviceStatus
   │          │
   │          ▼
   ├──── TelemetryService
   │          │
   │          ▼
   │        Queue
   │          │
   │          ▼
   ├──── ProtocolEncoder
   │          │
   │          ▼
   └──── UartService
              │

================ USB-UART =======================

              │
Qt            ▼

SerialManager
      │
      ▼
ProtocolParser
      │
      ▼
DeviceSession
      │
      │ DeviceStatus
      ▼
DeviceManager
      │
      ├─────────────→ DevicePanel
      │
      ├─────────────→ AlarmManager
      │
      └─────────────→ DatabaseManager
```

---

# 29. 三个最重要的边界

建议始终坚持：

```text
SystemMonitor
不知道 UART 存在。
```

```text
UartService
不知道 CPU 温度是什么。
```

```text
DevicePanel
不知道串口是 COM3 还是 COM7。
```

只要守住这三个边界，后续扩展到：

- TCP
- WebSocket
- 多设备
- SQLite
- 报警
- 远程控制

都会比较自然。

---

# 30. 推荐第一阶段落地顺序

建议按下面顺序写：

```text
1. ESP32 UartService
2. Qt SerialManager
3. 定义 Length + JSON 协议
4. ProtocolEncoder / ProtocolParser
5. DeviceStatus
6. SystemMonitor
7. MonitorTask + Queue
8. DeviceSession
9. DevicePanel
10. 在线/离线检测
```

当下面这条链打通：

```text
ESP32
  ↓
DeviceStatus
  ↓
JSON
  ↓
UART
  ↓
Qt
  ↓
ProtocolParser
  ↓
DeviceSession
  ↓
UI
```

再开始增加：

```text
Alarm
SQLite
曲线
远程控制
多设备
```

这样整个项目最不容易失控。
