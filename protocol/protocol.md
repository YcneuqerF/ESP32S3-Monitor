# ESP32-S3 Monitor Wire Protocol

每帧由一个 2 字节无符号长度和 JSON 负载组成。长度字段采用网络字节序（高字节在前），仅表示 JSON 的 UTF-8 字节数，不包含长度头自身。最大负载为 65535 字节。

```text
+----------------+---------------------------+
| uint16_be size | UTF-8 JSON payload         |
+----------------+---------------------------+
```

状态帧：

```json
{"type":"status","device":"ESP32S3-001","firmware":"1.0.0","uptime":128348,"cpu":{"core0":0,"core1":0,"freq":240},"memory":{"heapFree":213432,"heapMinimum":189212,"psramFree":0},"temperature":46.5,"wifi":{"connected":false,"rssi":0},"resetReason":"POWERON_RESET","watchdogCount":0}
```

`uptime` 单位为毫秒，堆字段单位为字节，温度单位为摄氏度，CPU 负载范围为 0–100。当前固件没有开启 FreeRTOS 运行时统计时，CPU 负载报告为 `0`。

PC 到设备的命令沿用同一帧格式：

```json
{"cmd":"get_status"}
{"cmd":"set_report_interval","interval":500}
```

