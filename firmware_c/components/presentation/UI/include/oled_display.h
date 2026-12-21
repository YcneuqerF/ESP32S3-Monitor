#pragma once

#include "esp_err.h"

/**
 * @brief 启动 OLED 信息显示任务，需先初始化 OLED 和系统监控模块。
 * @retval ESP_OK 启动成功；ESP_ERR_NO_MEM 任务创建失败。
 */
esp_err_t oled_display_start(void);
