#include "wifi_service.h"
#include "wifi_setting.h"

#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "time_service.h"
#include "esp_netif_sntp.h"
#include "nvs.h"
#include <string.h>
#include "ui_display.h"

static const char *TAG = "WIFI_SERVICE";
static EventGroupHandle_t wifi_event;
#define WIFI_CONNECTED_BIT  BIT0
#define WIFI_FAIL_BIT       BIT1
#define SNTP_SYNCED_BIT     BIT2

#define WIFI_NVS_NAMESPACE  "wifi_cfg"
#define WIFI_NVS_KEY_SSID   "ssid"
#define WIFI_NVS_KEY_PWD    "pwd"
#define WIFI_RETRY_MAX      5

static wifi_ap_record_t scan_records[DEFAULT_SCAN_LIST_SIZE];
static uint16_t s_scan_count;
static SemaphoreHandle_t s_scan_lock;

/* 连接状态由事件循环任务和调用者任务共享 */

/* 临界区自旋锁spinlock */
static portMUX_TYPE s_conn_lock = portMUX_INITIALIZER_UNLOCKED;
static bool s_want_connected;       /* 用户是否希望保持连接（决定断线是否重连） */
static int s_retry_num;
/* volatile 这个变量随时可能被当前函数看不到的代码修改（另一个任务、中断等），
 * 因此不要把它优化成寄存器缓存。它只影响编译器的优化行为；不提供原子性、锁或线程同步
 * 在工程编译选项'-03'下(顶层Cmake中)单线程语义里编译器看不到“另一个任务会改这个变量”。
 * 和临界区自旋锁可以是二选一的选项， 
 * 1. 在读写这个变量的时候，如果变量当前别的地方正在临界区内被读写，自旋锁生效，等待获得锁之后才进行读写操作，保证每次用的都是最新的
 * 2. 如果定义成volatile，那么每次读都强制从内存重新加载，每次写都真正写回内存，编译器不会缓存或删除这些访问，于是每次读的时候都能读到最新的 */
static volatile uint8_t s_last_disconnect_reason;
static char s_pending_ssid[WIFI_SSID_MAX_LEN + 1];
static char s_pending_password[WIFI_PASSWORD_MAX_LEN + 1];

/* WIFI默认配置 */
#define WIFICONFIG()   {                            \
    .sta = {                                        \
        .ssid = DEFAULT_SSID,                       \
        .password = DEFAULT_PWD,                    \
        .threshold.authmode = WIFI_AUTH_WPA2_PSK,   \
    },                                              \
}

static void prv_notify_ui(ui_event_type_t type)
{
    const ui_event_t ev = {
        .type = type,
    };
    ui_post(&ev);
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
    case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
        ESP_LOGW(TAG, "四次握手超时");
        break;
    default:
        ESP_LOGW(TAG, "断开原因码：%u", (unsigned)reason_code);
        break;
    }
}

/* ---------- NVS 凭据保存 ---------- */

static void prv_save_credentials(const char *ssid, const char *password)
{
    nvs_handle_t handle;
    esp_err_t err = nvs_open(WIFI_NVS_NAMESPACE, NVS_READWRITE, &handle);
    if (err == ESP_OK) {
        err = nvs_set_str(handle, WIFI_NVS_KEY_SSID, ssid);
        if (err == ESP_OK) {
            err = nvs_set_str(handle, WIFI_NVS_KEY_PWD, password);
        }
        if (err == ESP_OK) {
            err = nvs_commit(handle);
        }
        nvs_close(handle);
    }
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "save credentials failed: %s", esp_err_to_name(err));
    }
}

static void prv_save_credentials_task(void *arg)
{
    (void)arg;
    char ssid[WIFI_SSID_MAX_LEN + 1];
    char password[WIFI_PASSWORD_MAX_LEN + 1];

    portENTER_CRITICAL(&s_conn_lock);
    memcpy(ssid, s_pending_ssid, sizeof(ssid));
    memcpy(password, s_pending_password, sizeof(password));
    portEXIT_CRITICAL(&s_conn_lock);

    prv_save_credentials(ssid, password);
    vTaskDelete(NULL);
}

bool wifi_service_get_saved_password(const char *ssid, char *password, size_t size)
{
    if (ssid == NULL || password == NULL || size == 0) return false;

    nvs_handle handle;
    if (nvs_open(WIFI_NVS_NAMESPACE, NVS_READONLY, &handle) != ESP_OK){
        return false;
    }

    char saved_ssid[WIFI_SSID_MAX_LEN + 1] = {0};
    size_t ssid_len = sizeof(saved_ssid);
    bool found = false;
    if (nvs_get_str(handle, WIFI_NVS_KEY_SSID, saved_ssid, &ssid_len) == ESP_OK &&
        strcmp(saved_ssid, ssid) == 0){
        size_t pwd_len = size;
        /* 找到了ssid才继续找pwd */
        if (nvs_get_str(handle, WIFI_NVS_KEY_PWD, password, &pwd_len) == ESP_OK){
            found = true;
        }
    }
    nvs_close(handle);
    return found;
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

    /* 扫描要连接的WIFI事件 */
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START)
    {
        // ui send
        // ESP_ERROR_CHECK(esp_wifi_connect());
        ESP_LOGI(TAG, "wifi ready to scan.");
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
    /* 连接WIFI失败或者用户主动断开连接事件 */
    else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED)
    {
        /* 尝试重连 */
        /** TODO2
         * 重连这里考虑前5次快速重连，超过5次后，每隔30s尝试一次，获取到IP之后将重试次数清零。
         * 主要是考虑到这样的场景：假设路由器断电一分钟，开发板在此期间已经重试了 5 次，
         * 那么路由器重新通电后，按照目前的代码，开发板将不会再主动连接。
         * 
         * 这里还需要再改一下，应该仅在用户要求保持连接的时候执行重连的逻辑，否则直接跳过
         */

        const wifi_event_sta_disconnected_t *disconnected = (const wifi_event_sta_disconnected_t *)event_data;
        const bool was_connected = (xEventGroupGetBits(wifi_event) & WIFI_CONNECTED_BIT) != 0;

        xEventGroupClearBits(wifi_event, WIFI_CONNECTED_BIT | SNTP_SYNCED_BIT);
        // portENTER_CRITICAL(&s_conn_lock);
        s_last_disconnect_reason = disconnected->reason;
        // portEXIT_CRITICAL(&s_conn_lock);
        ESP_LOGW(TAG, "connect to the AP fail");
        ESP_LOGW(TAG, "reason code = %u, rssi = %d",
                 (unsigned)disconnected->reason, disconnected->rssi);
        prv_wifi_log_disconnect_reason(disconnected->reason);

        if (was_connected){
            /* 连接曾经成功过，先通知UI已断开，后续如果重连成功再发CONNECTED */
            prv_notify_ui(UI_EVENT_WIFI_DISCONNECTED);
        }
        /* 用户是否主动想连接 */
        bool want_connnected;
        int retry_num;
        portENTER_CRITICAL(&s_conn_lock);
        want_connnected = s_want_connected;
        retry_num = s_retry_num;
        portEXIT_CRITICAL(&s_conn_lock);

        if (!want_connnected){
            /* 用户主动想要断开，或者上电后本来就没有连接请求：直接return不触发重连逻辑 */
            return;
        }

        const bool auth_failure = disconnected->reason == WIFI_REASON_AUTH_FAIL ||
                                  disconnected->reason == WIFI_REASON_AUTH_EXPIRE ||
                                  disconnected->reason == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT ||
                                  disconnected->reason == WIFI_REASON_HANDSHAKE_TIMEOUT ||
                                  disconnected->reason == WIFI_REASON_MIC_FAILURE;
        
        if (!auth_failure && retry_num < WIFI_RETRY_MAX){
            /* 如果不是auth失败或者重试次数达到上限，继续重连 */
            esp_err_t err = esp_wifi_connect();
            if (err == ESP_OK){
                portENTER_CRITICAL(&s_conn_lock);
                s_retry_num++;
                portEXIT_CRITICAL(&s_conn_lock);
                ESP_LOGI(TAG, "WIFI reconnect requested (%d/%d)", retry_num+1, WIFI_RETRY_MAX);
                return;
            }
            if (err == ESP_ERR_WIFI_STATE){
                /* 已经有连接流程在进行，忽略 */
                ESP_LOGI(TAG, "WIFI connect already in progress");
                return;
            }
            if (err == ESP_ERR_WIFI_NOT_STARTED){
                ESP_LOGI(TAG, "WIFI stopped, skipping reconnect");
            }else{
                ESP_LOGW(TAG, "WIFI reconnect request failed: %s", esp_err_to_name(err));
            }
        }
        /* 密码错误类原因，或重试次数用尽：停止重连并通知UI连接失败 */
        portENTER_CRITICAL(&s_conn_lock);
        s_want_connected = false;
        s_retry_num = 0;
        portEXIT_CRITICAL(&s_conn_lock);
        xEventGroupSetBits(wifi_event, WIFI_FAIL_BIT);
        prv_notify_ui(UI_EVENT_WIFI_CONNECT_FAILED);

        // if (s_retry_num < 5)
        // {
        //     esp_err_t err = esp_wifi_connect();
        //     if (err == ESP_OK) {
        //         ++s_retry_num;
        //         ESP_LOGI(TAG, "WiFi reconnect requested (%d/5)", s_retry_num);
        //     } else if (err == ESP_ERR_WIFI_NOT_STARTED) {
        //         ESP_LOGI(TAG, "WiFi stopped, skipping reconnect");
        //         return;
        //     } else {
        //         ESP_LOGW(TAG, "WiFi reconnect request failed: %s", esp_err_to_name(err));
        //         xEventGroupSetBits(wifi_event, WIFI_FAIL_BIT);
        //     }
        // }
        // else
        // {
        //     xEventGroupSetBits(wifi_event, WIFI_FAIL_BIT);
        // }
        // const wifi_event_sta_disconnected_t *disconnected = (wifi_event_sta_disconnected_t *)event_data;
        // ESP_LOGW(TAG, "connect to the AP fail");
        // ESP_LOGW(TAG, "reason code = %u, rssi = %d", (unsigned)disconnected->reason, disconnected->rssi);
        // prv_wifi_log_disconnect_reason(disconnected->reason);
    }
    else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_SCAN_DONE){
        const wifi_event_sta_scan_done_t *done = (wifi_event_sta_scan_done_t *)event_data;
        if (done->status != 0){
            ESP_LOGW(TAG, "wifi scan failed.");
            esp_wifi_clear_ap_list(); /* 失败时释放驱动里可能残留的结果 */
            prv_notify_ui(UI_EVENT_WIFI_SCAN_FAILED);
            return;
        }
        uint16_t number = DEFAULT_SCAN_LIST_SIZE;
        xSemaphoreTake(s_scan_lock, portMAX_DELAY);
        memset(scan_records, 0, sizeof(scan_records));
        esp_err_t err = esp_wifi_scan_get_ap_records(&number, scan_records);
        s_scan_count = (err == ESP_OK) ? number : 0;
        xSemaphoreGive(s_scan_lock);
        ESP_LOGI(TAG, "wifi scan done: %u AP(s)", (unsigned)s_scan_count);
        prv_notify_ui(err == ESP_OK ? UI_EVENT_WIFI_SCAN_DONE : UI_EVENT_WIFI_SCAN_FAILED);
    }
    /* 成功从AP处获取IP */
    else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP)
    {
        // ui send

        ip_event_got_ip_t *event = (ip_event_got_ip_t *)event_data;
        ESP_LOGI(TAG, "Got ip:" IPSTR, IP2STR(&event->ip_info.ip));
        portENTER_CRITICAL(&s_conn_lock);
        s_last_disconnect_reason = 0;
        s_retry_num = 0;
        portEXIT_CRITICAL(&s_conn_lock);
        xEventGroupSetBits(wifi_event, WIFI_CONNECTED_BIT);
        xEventGroupClearBits(wifi_event, WIFI_FAIL_BIT);

        /* 连接成功后，把SSID和PWD保存到NVS */
        if (xTaskCreate(prv_save_credentials_task, "wifi_nvs", 3072, NULL, 3, NULL) != pdPASS){
            ESP_LOGW(TAG, "credentials save task create failed");
        }

        /* 启动网络校时 */
        esp_err_t err = time_service_start();
        if (err != ESP_OK)
            ESP_LOGW(TAG, "SNTP start failed: %s", esp_err_to_name(err));

        prv_notify_ui(UI_EVENT_WIFI_CONNECTED);
    }
    else if (event_base == NETIF_SNTP_EVENT && event_id == NETIF_SNTP_TIME_SYNC){
        xEventGroupSetBits(wifi_event, SNTP_SYNCED_BIT);
        ESP_LOGI(TAG, "SNTP synchronization completed.");
    }
}

esp_err_t wifi_service_scan_start(void)
{
    // uint16_t number = DEFAULT_SCAN_LIST_SIZE;
    // // wifi_ap_record_t ap_info[DEFAULT_SCAN_LIST_SIZE];
    // uint16_t ap_count;
    // memset(scan_records, 0, sizeof(scan_records));

    // esp_err_t err;
    // // 不要阻塞，否则ui任务可能会卡住
    // err = esp_wifi_scan_start(NULL, false);
    // if (err != ESP_OK){
    //     ESP_LOGE(TAG, "error occured while scanning wifi: %s", esp_err_to_name(err));
    //     return err;
    // }
    // err = esp_wifi_scan_get_ap_num(&ap_count);
    // if (err != ESP_OK){
    //     ESP_LOGE(TAG, "error occured while getting ap's number: %s", esp_err_to_name(err));
    //     return err;
    // }

    // // 规定了number的固定数值，扫描到的wifi会按信号强度排序，第13个之后的会被丢弃，保证内存安全
    // esp_wifi_scan_get_ap_records(&number, scan_records);

    /* 非阻塞扫描，完成后由 WIFI_EVENT_SCAN_DONE 通知UI */
    esp_err_t err = esp_wifi_scan_start(NULL, false);
    if (err != ESP_OK){
        ESP_LOGW(TAG, "wifi scan start failed with: %s", esp_err_to_name(err));
    }
    return err;
}

size_t wifi_service_scan_snapshot(wifi_ap_record_t *out, size_t max)
{
    if (out == NULL || max == 0 || s_scan_lock == NULL) return 0;
    xSemaphoreTake(s_scan_lock, portMAX_DELAY);
    size_t n = s_scan_count < max ? s_scan_count : max;
    memcpy(out, scan_records, n*sizeof(out[0]));
    xSemaphoreGive(s_scan_lock);
    return n;
}

esp_err_t wifi_service_connect(const char *ssid, const char *password)
{
    if (wifi_event == NULL) return ESP_ERR_INVALID_STATE;

    if (ssid == NULL || ssid[0] == '\0' || password == NULL) return ESP_ERR_INVALID_ARG;

    const size_t ssid_len = strlen(ssid);
    const size_t password_len = strlen(password);
    if (ssid_len > WIFI_SSID_MAX_LEN || password_len > WIFI_PASSWORD_MAX_LEN){
        return ESP_ERR_INVALID_ARG;
    }

    /* wifi连接设置，连接的时候需要把这个传给 set_config */
    wifi_config_t wifi_config = {0};
    memcpy(wifi_config.sta.ssid, ssid, ssid_len);
    memcpy(wifi_config.sta.password, password, password_len);
    /*
     * 阈值设为 OPEN 表示接受开放及各种加密方式的 AP。
     * 不要沿用原先固定的 WIFI_AUTH_WPA2_PSK，否则开放/WPA/WPA3 AP 会被拒绝。
     */
    wifi_config.sta.threshold.authmode = WIFI_AUTH_OPEN;

    xEventGroupClearBits(wifi_event, WIFI_CONNECTED_BIT | WIFI_FAIL_BIT | SNTP_SYNCED_BIT);

    /* 先关闭自动重连，避免断开旧AP时按旧配置重连 */
    portENTER_CRITICAL(&s_conn_lock);
    s_want_connected = false;
    portEXIT_CRITICAL(&s_conn_lock);
    /* 先断开当前连接的ap再连接，未连接时会返回错误，这里忽略 */
    esp_wifi_disconnect();

    esp_err_t err = esp_wifi_set_config(WIFI_IF_STA, &wifi_config);
    if (err != ESP_OK){
        ESP_LOGE(TAG, "esp_wifi_set_config failed: %s", esp_err_to_name(err));
        prv_notify_ui(UI_EVENT_WIFI_CONNECT_FAILED);
        return err;
    }

    portENTER_CRITICAL(&s_conn_lock);
    memcpy(s_pending_ssid, ssid, ssid_len + 1);
    memcpy(s_pending_password, password, password_len + 1);
    s_retry_num = 0;
    s_last_disconnect_reason = 0;
    s_want_connected = true;
    portEXIT_CRITICAL(&s_conn_lock);
    
    err = esp_wifi_connect();
    if (err != ESP_OK){
        ESP_LOGE(TAG, "esp_wifi_connect failed: %s", esp_err_to_name(err));
        portENTER_CRITICAL(&s_conn_lock);
        s_want_connected = false;
        portEXIT_CRITICAL(&s_conn_lock);
        xEventGroupSetBits(wifi_event, WIFI_FAIL_BIT);
        prv_notify_ui(UI_EVENT_WIFI_CONNECT_FAILED);
    }
    return err;
}

void wifi_service_disconnect(void)
{
    if (wifi_event == NULL) return;

    portENTER_CRITICAL(&s_conn_lock);
    s_want_connected = false;
    s_retry_num = 0;
    portEXIT_CRITICAL(&s_conn_lock);
    xEventGroupClearBits(wifi_event, WIFI_CONNECTED_BIT | WIFI_FAIL_BIT | SNTP_SYNCED_BIT);

    esp_err_t err = esp_wifi_disconnect();
    if (err != ESP_OK){
        ESP_LOGW(TAG, "wifi disconnect failed: %s", esp_err_to_name(err));
    }
}

uint8_t wifi_service_last_disconnect_reason(void)
{
    portENTER_CRITICAL(&s_conn_lock);
    uint8_t reason = s_last_disconnect_reason;
    portEXIT_CRITICAL(&s_conn_lock);
    return reason;
}


void wifi_service_init(void)
{
    static esp_netif_t *sta_netif = NULL;
    wifi_event = xEventGroupCreate();
    if (wifi_event == NULL){ 
        ESP_LOGW(TAG, "Event Group Created failed.");
        return;
    }
    s_scan_lock = xSemaphoreCreateMutex();
    if (s_scan_lock == NULL){
        ESP_LOGW(TAG, "scan mutex creat failed.");
        vEventGroupDelete(wifi_event);
        wifi_event = NULL;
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
    /* extra: 注册sntp回调 */
    ESP_ERROR_CHECK(esp_event_handler_register(NETIF_SNTP_EVENT, NETIF_SNTP_TIME_SYNC, &wifi_event_handler, NULL));
    /* 7. 设置为 WIFI_MODE_STA */
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    
    /* 8. 设置 SSID、密码等参数 */
    // wifi_config_t wifi_config = WIFICONFIG();
    // ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));

    /* new 8. 开机不自动连接，等待用户在 WiFi 页面选择 AP 后调用 wifi_service_connect() */

    /* 9. 启动 Wi-Fi */
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_LOGI(TAG, "wifi initialization finished.");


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