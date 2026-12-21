#include "time_service.h"

#include "esp_netif_sntp.h"
#include "esp_log.h"
#include <time.h>
#include <sys/time.h>
#include <stdbool.h>

#define NTP_SERVER "ntp.aliyun.com"
#define TIME_FORMAT "%Y-%m-%d %H:%M:%S"
static const char *TAG = "TIME_SERVICE";
/**
 * WIFI断线重连后，可能再次触发IP事件，而ESP-IDF规定，在没有调用`esp_netif_sntp_deinit()`
 * 的情况下esp_netif_sntp_init()只能初始化一次，而esp_netif_sntp_start()可以重新启动已经初始化的服务，所以这里需要一个flag
 */
static bool s_sntp_initialized = false;

// static void sntp_event_handler(void *arg, esp_event_base_t base, int32_t id, void *data)
// {

// }

/**
 * @brief SNTP 时间同步成功回调函数。
 * @param[in] tv 同步后的时间。
 * @retval 无。
 */
static void time_sync_callback(struct timeval *tv)
{
    struct tm local;
    char buffer[64];

    time_t now = tv->tv_sec;
    if (localtime_r(&now, &local) == NULL) return;

    if (strftime(buffer, sizeof(buffer), TIME_FORMAT, &local) > 0)
        ESP_LOGI(TAG, "Time Synchronized: %s", buffer);
    
}

esp_err_t time_service_start(void)
{
    esp_err_t err;
    if (!s_sntp_initialized){
        esp_sntp_config_t config = ESP_NETIF_SNTP_DEFAULT_CONFIG(NTP_SERVER);
        config.start = false;   // Default_CONFIG中会自动把start置true，这里重新置false，是为了把初始化和启动分开管理
        config.sync_cb = time_sync_callback; // config中加入回调函数
        
        err = esp_netif_sntp_init(&config);
        if (err != ESP_OK) return err;

        s_sntp_initialized = true;
    }
    // 这里假设 time_service_start() 仅由同一个 Wi-Fi 事件处理任务调用
    return esp_netif_sntp_start();
}