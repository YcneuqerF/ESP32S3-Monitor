#ifndef _WIFI_SERVICE_H_
#define _WIFI_SERVICE_H_

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include "esp_err.h"
#include "esp_wifi.h"

#define DEFAULT_SCAN_LIST_SIZE  12

/* SSID最多32字节；WPA/WPA2/WPA3 口令最长63字节 */
#define WIFI_SSID_MAX_LEN       32
#define WIFI_PASSWORD_MAX_LEN   63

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

/**
 * @brief 使用指定 SSID/密码发起连接（异步，结果通过 UI_EVENT_WIFI_CONNECTED / FAILED 通知）
 * @param ssid     AP 的 SSID，不能为空
 * @param password AP 密码；开放网络传空字符串 ""
 * @retval ESP_OK 已发起连接；其他值为参数或 WiFi 驱动错误
 * @note 连接成功拿到 IP 后会把 SSID/密码保存到 NVS
 */
esp_err_t wifi_service_connect(const char *ssid, const char *password);

/**
 * @brief 主动断开当前连接，并停止自动重连
 * @retval 无
 */
void wifi_service_disconnect(void);

/**
 * @brief 查询 NVS 中是否保存了该 SSID 的密码
 * @param ssid     [in]  要查询的 SSID
 * @param password [out] 输出密码缓冲
 * @param size     [in]  输出缓冲大小（建议 WIFI_PASSWORD_MAX_LEN + 1）
 * @retval true 找到并已拷贝密码；false 没有保存或参数无效
 */
bool wifi_service_get_saved_password(const char *ssid, char *password, size_t size);

/**
 * @brief 最近一次断开事件的 reason code（连接成功后清零）
 * @retval 802.11 reason code，0 表示没有断开记录
 */
uint8_t wifi_service_last_disconnect_reason(void);

bool wifi_service_wait_ota_ready(uint32_t timeout_ms);
#endif