#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "driver/gpio.h"
#include "esp_err.h"

/** 红外接收模块输出连接的 ESP32-S3 GPIO。 */
#define RMT_IN_GPIO_PIN GPIO_NUM_2

/** @brief 一次已解码的 NEC 按键；重复帧沿用上次的地址和命令。 */
typedef struct {
    uint16_t address;
    uint16_t command;
    bool repeat;
} rmt_nec_frame_t;

/**
 * @brief 创建并使能 RMT 接收通道。
 * @retval ESP_OK 成功；ESP_ERR_INVALID_STATE 已初始化；其他值为驱动错误。
 */
esp_err_t rmt_nec_rx_init(void);

/**
 * @brief 等待下一帧并解码；每次调用都会重新启动一次 RMT 接收。
 * @param frame [out] 有效 NEC 按键或重复帧。
 * @retval ESP_OK 解码成功；ESP_ERR_INVALID_RESPONSE 时序或数据校验失败；
 *         ESP_ERR_NOT_FOUND 在收到按键前出现重复帧；其他值为驱动错误。
 * @note 只能从单个任务调用，且接收期间不能释放驱动持有的符号缓冲区。
 */
esp_err_t rmt_nec_rx_read(rmt_nec_frame_t *frame);
