#ifndef _WIFI_SERVICE_H_
#define _WIFI_SERVICE_H_

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

/**
 * @brief wifi initialization function
 * @retval none
 */
void wifi_service_init(void);

/**
 * @brief wifi connection state.
 * @retval true if wifi is connected.
 */
bool wifi_service_is_connected(void);

/**
 * 这里把初始化和等待联网的逻辑分开了，方便由真正需要网络的任务（如OTA）来调用下面这个函数
 */
bool wifi_service_wait_connected(uint32_t timeout_ms);


bool wifi_service_wait_ota_ready(uint32_t timeout_ms);
#endif