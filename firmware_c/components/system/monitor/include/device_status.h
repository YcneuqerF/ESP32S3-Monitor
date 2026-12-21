#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_chip_info.h"

/**
 * @brief 双核负载及 CPU 频率快照。
 * @note 负载字段表示最近一次采样窗口内各核心的非空闲时间百分比。
 */
typedef struct {
    float core0Load;       /**< 核心 0 负载百分比 */
    float core1Load;       /**< 核心 1 负载百分比 */
    uint32_t frequencyMHz; /**< CPU 频率，单位 MHz */
    esp_chip_info_t chip_info; /**< CPU信息结构体  */
} CpuStatus;

/**
 * @brief 内存可用量及启动后的最低空闲量。
 */
typedef struct {
    uint32_t flash_size;
    uint32_t freeHeap;        /**< 当前空闲堆字节数 */
    uint32_t minimumFreeHeap; /**< 历史最低空闲堆字节数 */
    uint32_t freePsram;       /**< 当前空闲 PSRAM 字节数 */
    size_t psram_size;        /* PSRAM大小 */
} MemoryStatus;

/**
 * @brief Wi-Fi 连接状态及信号强度。
 * @note 当前固件未采集 Wi-Fi 数据，字段保持默认值。
 */
typedef struct {
    bool connected; /**< 是否已连接 */
    int rssi;       /**< 信号强度，单位 dBm */
} WifiStatus;

/**
 * @brief 一次系统遥测采样，供串口协议和 OLED 显示使用。
 */
typedef struct {
    uint64_t uptimeMs;      /**< 运行时间，单位毫秒 */
    float temperature;      /**< 芯片内部温度，单位摄氏度 */
    CpuStatus cpu;          /**< CPU 状态 */
    MemoryStatus memory;    /**< 内存状态 */
    WifiStatus wifi;        /**< Wi-Fi 状态 */
    uint32_t resetReason;   /**< ESP-IDF 复位原因枚举值 */
    uint32_t watchdogCount; /**< 看门狗次数，当前未采集 */
} DeviceStatus;
