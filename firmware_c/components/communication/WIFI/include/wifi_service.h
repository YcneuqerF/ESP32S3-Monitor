#ifndef _WIFI_SERVICE_H_
#define _WIFI_SERVICE_H_

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include "esp_err.h"
#include "esp_wifi.h"

#define DEFAULT_SCAN_LIST_SIZE  12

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


/**
 * @brief 非阻塞触发一次扫描，结果在 WIFI_EVENT_SCAN_DONE 后可用 wifi_service_scan_snapshot() 读取
 * @retval ESP_OK 已开始扫描；其他值见 esp_wifi_scan_start()
 */
esp_err_t wifi_service_scan_start(void);

/**
 * @brief 拷贝最近一次扫描结果到 out（驱动返回时已按 RSSI 从强到弱排序）
 * @param[out] out  接收缓冲
 * @param[in] max  out 可容纳的 AP 数量
 * @retval 实际拷贝的 AP 数量；参数无效或未初始化时返回 0
 */
size_t wifi_service_scan_snapshot(wifi_ap_record_t *out, size_t max);

bool wifi_service_wait_ota_ready(uint32_t timeout_ms);
#endif