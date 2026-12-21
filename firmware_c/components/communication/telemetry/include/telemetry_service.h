#pragma once

#include <stdbool.h>

/** @brief 手动日志帧的发送方式。 */
typedef enum {
    TELEMETRY_LOG_QUEUED, /**< 将帧交给唯一的 UART 发送任务。 */
    TELEMETRY_LOG_DIRECT  /**< 当前任务持有 UART 发送互斥锁并写入整帧。 */
} telemetry_log_mode_t;

/** @brief 手动日志帧的级别。 */
typedef enum {
    TELEMETRY_LOG_INFO,
    TELEMETRY_LOG_WARN,
    TELEMETRY_LOG_ERROR
} telemetry_log_level_t;

/**
 * @brief 将指定文本作为 JSON 日志帧发给 Qt，不捕获 ESP_LOG 输出。
 * @param level 日志级别。
 * @param tag 模块名，最多 32 字节。
 * @param message UTF-8 文本，最多 160 字节。
 * @param mode 选择排队或互斥锁直发。
 * @retval true 已入队或整帧已写入 UART；false 参数无效、未初始化或发送失败。
 * @note 两种方式都只能在任务上下文调用。入队成功不代表已发送到 PC。
 * 注意，当前uart驱动代码中，发送缓冲区大小为0，uart_write_bytes()可能阻塞调用任务直至写入完成，因此最好不要在ISR中使用此函数的直发模式。
 */
bool telemetry_log_send(telemetry_log_level_t level, const char *tag,
                        const char *message, telemetry_log_mode_t mode);

/**
 * @brief 创建遥测队列以及采集、发送和命令处理任务。
 * @retval 无。
 */
void telemetry_service_init(void);
