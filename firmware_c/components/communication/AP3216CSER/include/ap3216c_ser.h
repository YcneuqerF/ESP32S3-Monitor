#pragma once

#include "esp_err.h"

/**
 * @brief 启动 AP3216C 周期采样任务。
 * @retval ESP_OK 启动成功；ESP_ERR_INVALID_STATE 已启动；ESP_ERR_NO_MEM 任务创建失败。
 * @note 需先完成 ap3216c_init() 和 ui_display_start()。
 */
esp_err_t ap3216c_start_ser(void);
