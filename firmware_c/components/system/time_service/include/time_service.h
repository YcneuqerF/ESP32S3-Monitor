#ifndef _TIME_SERVICE_H_
#define _TIME_SERVICE_H_

#include "esp_err.h"

/**
 * @brief 初始化并启动 SNTP 网络校时服务。
 * @retval ESP_OK 启动成功。
 * @retval 其他 ESP-IDF 错误码。
 */
esp_err_t time_service_start(void);

#endif 