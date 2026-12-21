#pragma once

#include "esp_err.h"

/**
 * @brief 创建唯一的红外接收服务任务，将 NEC 按键投递给 LCD 界面。
 * @retval ESP_OK 启动成功；ESP_ERR_INVALID_STATE 已启动；ESP_ERR_NO_MEM 任务创建失败。
 * @note 先调用 rmt_nec_rx_init() 和 ui_display_start()。
 */
esp_err_t rmt_ser_start(void);
