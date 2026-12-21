#include "wifi_service.h"
#include "wifi_setting.h"

#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "time_service.h"
#include "esp_netif_sntp.h"

static const char *TAG = "WIFI_SERVICE";
static EventGroupHandle_t wifi_event;
#define WIFI_CONNECTED_BIT  BIT0
#define WIFI_FAIL_BIT       BIT1
#define SNTP_SYNCED_BIT     BIT2

/* WIFI默认配置 */
#define WIFICONFIG()   {                            \
    .sta = {                                        \
        .ssid = DEFAULT_SSID,                       \
        .password = DEFAULT_PWD,                    \
        .threshold.authmode = WIFI_AUTH_WPA2_PSK,   \
    },                                              \
}

static void prv_wifi_log_disconnect_reason(uint8_t reason_code)
{
    switch (reason_code)
    {
    case WIFI_REASON_NO_AP_FOUND:
        ESP_LOGW(TAG, "未找到目标 AP");
        break;
    case WIFI_REASON_AUTH_FAIL:
        ESP_LOGW(TAG, "认证失败");
        break;
    case WIFI_REASON_HANDSHAKE_TIMEOUT:
        ESP_LOGW(TAG, "握手超时");
        break;
    default:
        ESP_LOGW(TAG, "断开原因码：%u", (unsigned)reason_code);
        break;
    }
}

/**
 * @brief WIFI连接回调函数
 * @param[in] arg:传入网卡控制块
 * @param[in] event_base:WIFI事件
 * @param[in] event_id:事件ID
 * @param[in] event_data:事件数据
 * @retval 无
 */
static void wifi_event_handler(void *arg,
                               esp_event_base_t event_base,
                               int32_t event_id,
                               void *event_data)
{
    static int s_retry_num = 0;
    /**
     * TODO1
     * ui事件
     */
    /* 扫描要连接的WIFI事件 */
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START)
    {
        // ui send

        ESP_ERROR_CHECK(esp_wifi_connect());
    }
    /* 连接WIFI事件 */
    else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_CONNECTED)
    {
        // ui send

        wifi_event_sta_connected_t *connected = (wifi_event_sta_connected_t *)event_data;
        ESP_LOGI(TAG, "connect to the AP successfully.");
        // 用%.*s限制输出长度，避免SSID占满32字节且没有\0时发生越界读取
        ESP_LOGI(TAG, "connected SSID:%.*s",
         (int)connected->ssid_len,
         (const char *)connected->ssid);
    }
    /* 连接WIFI失败事件 */
    else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED)
    {
        // ui send
        
        xEventGroupClearBits(wifi_event, WIFI_CONNECTED_BIT);
        /* 尝试重连 */
        /** TODO2
         * 重连这里考虑前5次快速重连，超过5次后，每隔30s尝试一次，获取到IP之后将重试次数清零。
         * 主要是考虑到这样的场景：假设路由器断电一分钟，开发板在此期间已经重试了 5 次，
         * 那么路由器重新通电后，按照目前的代码，开发板将不会再主动连接。
         */
        if (s_retry_num < 5)
        {
            esp_err_t err = esp_wifi_connect();
            if (err == ESP_OK) {
                ++s_retry_num;
                ESP_LOGI(TAG, "WiFi reconnect requested (%d/5)", s_retry_num);
            } else if (err == ESP_ERR_WIFI_NOT_STARTED) {
                ESP_LOGI(TAG, "WiFi stopped, skipping reconnect");
                return;
            } else {
                ESP_LOGW(TAG, "WiFi reconnect request failed: %s", esp_err_to_name(err));
                xEventGroupSetBits(wifi_event, WIFI_FAIL_BIT);
            }
        }
        else
        {
            xEventGroupSetBits(wifi_event, WIFI_FAIL_BIT);
        }
        const wifi_event_sta_disconnected_t *disconnected = (wifi_event_sta_disconnected_t *)event_data;
        ESP_LOGW(TAG, "connect to the AP fail");
        ESP_LOGW(TAG, "reason code = %u, rssi = %d", (unsigned)disconnected->reason, disconnected->rssi);
        prv_wifi_log_disconnect_reason(disconnected->reason);
    }
    /* 成功从AP处获取IP */
    else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP)
    {
        // ui send

        ip_event_got_ip_t *event = (ip_event_got_ip_t *)event_data;
        ESP_LOGI(TAG, "Got ip:" IPSTR, IP2STR(&event->ip_info.ip));
        s_retry_num = 0;
        xEventGroupSetBits(wifi_event, WIFI_CONNECTED_BIT);
        xEventGroupClearBits(wifi_event, WIFI_FAIL_BIT);
        /* 启动网络校时 */
        esp_err_t err = time_service_start();
        if (err != ESP_OK)
            ESP_LOGW(TAG, "SNTP start failed: %s", esp_err_to_name(err));
    }
    else if (event_base == NETIF_SNTP_EVENT && event_id == NETIF_SNTP_TIME_SYNC){
        xEventGroupSetBits(wifi_event, SNTP_SYNCED_BIT);
        ESP_LOGI(TAG, "SNTP synchronization completed.");
    }
}

void wifi_service_init(void)
{
    static esp_netif_t *sta_netif = NULL;
    wifi_event = xEventGroupCreate();
    if (wifi_event == NULL){ 
        ESP_LOGW(TAG, "Event Group Created failed.");
        return;
    }
    /* 1. 初始化TCP/IP协议栈 */
    ESP_ERROR_CHECK(esp_netif_init());
    /* 2. 创建默认事件循环 */
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    /* 3. 创建STA网络接口 */
    sta_netif = esp_netif_create_default_wifi_sta();
    assert(sta_netif);
    /* 4. 获取默认初始化配置 */
    wifi_init_config_t wifi_cfg = WIFI_INIT_CONFIG_DEFAULT();
    
    /* extra: 烧录时发现报错 ESP_ERR_NO_MEM 这里监测一下内存 */
    ESP_LOGI(TAG, "Free internal RAM: %u",(unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    ESP_LOGI(TAG, "Largest internal block: %u",(unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    ESP_LOGI(TAG, "Free DMA RAM: %u",(unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA));
    ESP_LOGI(TAG, "Free PSRAM: %u",(unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
    /* 5. 初始化 Wi-Fi 驱动 */
    // ESP_ERROR_CHECK(esp_wifi_init(&wifi_cfg));
    esp_err_t err = esp_wifi_init(&wifi_cfg);
    if (err != ESP_OK){
        ESP_LOGE(TAG, "WiFi init failed: %s", esp_err_to_name(err));
        return;
    }
    /* 6. 注册 Wi-Fi 和 IP 事件回调 */
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL));  // 这里NULL是注册回调函数时传入的自定义参数
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler, NULL)); // 和事件发生时随事件传给回调函数的参数不同
    /* 7. 设置为 WIFI_MODE_STA */
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    /* 8. 设置 SSID、密码等参数 */
    wifi_config_t wifi_config = WIFICONFIG();
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
    /* 9. 启动 Wi-Fi */
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_LOGI(TAG, "wifi_init_sta finished.");

    /* extra: 注册sntp回调 */
    ESP_ERROR_CHECK(esp_event_handler_register(NETIF_SNTP_EVENT, NETIF_SNTP_TIME_SYNC, &wifi_event_handler, NULL));
    // if (wifi_event == NULL) return false;
    // /* 等待连接成功后，ip生成 */
    // EventBits_t bits = xEventGroupWaitBits(wifi_event,
    //                                        WIFI_CONNECTED_BIT | WIFI_FAIL_BIT,
    //                                        pdFALSE,
    //                                        pdFALSE,
    //                                        portMAX_DELAY);
    // /* xEventGroupWaitBits() returns the bits before the call returned, hence we can test which event actually
    //  * happened. */
    // if (bits & WIFI_CONNECTED_BIT) {
    //     ESP_LOGI(TAG, "connected to ap SSID:%s",
    //              DEFAULT_SSID);
    // } else if (bits & WIFI_FAIL_BIT) {
    //     ESP_LOGW(TAG, "Failed to connect to SSID:%s",
    //              DEFAULT_SSID);
    // } else {
    //     ESP_LOGE(TAG, "UNEXPECTED EVENT");
    // }
}

bool wifi_service_is_connected(void)
{
    if (wifi_event == NULL) return false;
    
    return (xEventGroupGetBits(wifi_event) & WIFI_CONNECTED_BIT) != 0;
}

bool wifi_service_wait_connected(uint32_t timeout_ms)
{
    if (wifi_event == NULL) return false;
    /* 等待连接成功后，ip生成 */
    EventBits_t bits = xEventGroupWaitBits(wifi_event,
                                           WIFI_CONNECTED_BIT,
                                           pdFALSE,
                                           pdFALSE,
                                           pdMS_TO_TICKS(timeout_ms));
    return (bits & WIFI_CONNECTED_BIT) != 0;
}

bool wifi_service_wait_ota_ready(uint32_t timeout_ms)
{
    if (wifi_event == NULL) return false;
    const EventBits_t required_bits = WIFI_CONNECTED_BIT | SNTP_SYNCED_BIT;

    EventBits_t bits = xEventGroupWaitBits(wifi_event, 
                                            required_bits,
                                            pdFALSE,    // 返回时不清除事件位
                                            pdTRUE,     // 指定事件位必须全部满足才解除阻塞，超时除外
                                            pdMS_TO_TICKS(timeout_ms));

    return (bits & required_bits) == required_bits;

}