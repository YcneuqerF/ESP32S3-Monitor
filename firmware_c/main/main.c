#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/timers.h"

#include "esp_heap_task_info.h"
#include "esp_heap_caps.h"
#include "esp_random.h"
#include "esp_log.h"

#include "system_monitor.h"
#include "telemetry_service.h"
#include "uart_service.h"
#include "nvs_flash.h"
#include "led.h"
#include "spi.h"
#include "lcd.h"
#include "iic.h"
#include "xl9555.h"
#include "ble_ser.h"
#include "ui_display.h"
#include "oled_display.h"
#include "oled.h"
#include "ap3216c.h"
#include "ap3216c_ser.h"
#include "rmt_nec_rx.h"
#include "rmt_ser.h"
#include "wifi_setting.h"
#include "wifi_service.h"
#include "ota_service.h"

#include "esp_timer.h"

/* temp：OTA安装期间 UI 响应心跳 */
#define BENCH_HB_PERIOD_MS  5
#define BENCH_HB_PRIO       5

#include <stdio.h>
#include <time.h>

#define MAINTAG "mainapp"
i2c_obj_t i2c_obj_master;


static void bench_ota_stall_task(void *arg)
{
    (void)arg;
    int64_t last_us = esp_timer_get_time();
    int64_t start_us = 0;
    int64_t max_gap_us = 0;
    int64_t sum_gap_us = 0;
    uint32_t samples = 0;
    bool in_install = false;

    while(true){
        TickType_t period = pdMS_TO_TICKS(BENCH_HB_PERIOD_MS);
        vTaskDelay(period > 0 ? period : 1);

        const int64_t now_us = esp_timer_get_time();
        const int64_t gap_us = now_us - last_us;
        last_us = now_us;

        const ota_phase_t phase = ota_service_status().phase;
        if (phase == OTA_INSTALLING){
            if(!in_install){
                in_install = true;
                start_us = now_us;
                max_gap_us = 0;
                sum_gap_us = 0;
                samples = 0;
                ESP_LOGI("BENCH", "ota install window start");
            }
            if (gap_us > max_gap_us){
                max_gap_us = gap_us;
            }
            sum_gap_us += gap_us;
            samples++;
        }else if (in_install){
            ESP_LOGI("BENCH",
                     "ota_ui_stall max=%lld ms avg=%lld ms samples=%lu duration=%lld ms end_phase=%d",
                     (long long)(max_gap_us / 1000),
                     (long long)(samples ? (sum_gap_us / samples) / 1000 : 0),
                     (unsigned long)samples,
                     (long long)((now_us - start_us) / 1000),
                     (int)phase);

            in_install = false;
            if (phase == OTA_READY_TO_RESTART){
                break;
            }
        }
    }
    vTaskDelete(NULL);
}


/**
 * @brief 初始化 NVS，空间不足或版本不兼容时擦除后重试。
 * @retval ESP_OK 初始化成功；其他值为 NVS 错误码。
 */
static esp_err_t demo_nvs_init(void)
{
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ret = nvs_flash_erase();
        if (ret != ESP_OK) {
            return ret;
        }
        ret = nvs_flash_init();
    }
    return ret;
}

/**
 * OTA升级自检函数，这里用AP3216C是否正常作为自检的指标。注：此函数来源ota_service.h中的函数指针
 */
static esp_err_t board_self_test(esp_err_t sensor_init_result)
{
    /* 模拟自检失败，测试回滚功能 */
    // ESP_LOGW(MAINTAG, "Rollback test:forcing self-test failure in v6.");
    // return ESP_FAIL;

    if (sensor_init_result != ESP_OK){
        return sensor_init_result;
    }
    uint16_t ir, ps, als;
    /* 试着读取传感器数值 */
    return ap3216c_read_data(&ir, &ps, &als);
}

/**
 * @brief 初始化板载外设和服务，并周期性翻转运行指示灯。
 * @retval 无。
 */
void app_main(void)
{
    /* 初始化NVS */
    esp_err_t ret = demo_nvs_init();
    if(ret != ESP_OK){
        ESP_LOGE(MAINTAG, "NVS initialization failed: %s", esp_err_to_name(ret));
    }
    ESP_LOGI(MAINTAG, "NVS initialization succeed.");

    led_init();
    spi2_init();
    i2c_obj_master = iic_init(I2C_NUM_0);
    xl9555_init(i2c_obj_master);                        /* 初始化按键 */
    lcd_init();                                         /* LCD屏初始化 */
    ESP_ERROR_CHECK(ble_server_init());                 /* BLE GATT server */
    oled8080_init();
    ESP_ERROR_CHECK(rmt_nec_rx_init());
    const esp_err_t sensor_init_err = ap3216c_init(i2c_obj_master);
    if (sensor_init_err != ESP_OK) {
        ESP_LOGW(MAINTAG, "AP3216C initialization failed: %s",
                 esp_err_to_name(sensor_init_err));
    }
    uart_service_init();
    system_monitor_init();
    telemetry_service_init();
    ESP_ERROR_CHECK(oled_display_start());
    ESP_ERROR_CHECK(ui_display_start());                 /* 外设和服务就绪后启动图片解码 */
    ESP_ERROR_CHECK(rmt_ser_start());                     /* 红外接收任务 */

    /* self diagnostic, if fail, rollback */
    // ESP_LOGI(MAINTAG, "checking the new version...");
    esp_err_t self_check_err = ota_service_self_check(board_self_test, sensor_init_err);
    if (self_check_err == ESP_OK){
        ESP_LOGI(MAINTAG, "Running image marked VALID");
    }else{
        ESP_LOGI(MAINTAG, "error occured when self-checking: %s", esp_err_to_name(self_check_err));
    }

    if (sensor_init_err == ESP_OK) {
        const esp_err_t sensor_start_err = ap3216c_start_ser();
        if (sensor_start_err != ESP_OK) {
            ESP_LOGW(MAINTAG, "AP3216C sampling task failed: %s", esp_err_to_name(sensor_start_err));
            telemetry_log_send(TELEMETRY_LOG_WARN, 
                               MAINTAG,
                               "AP3216C sampling task failed",
                               TELEMETRY_LOG_DIRECT);
        }
    }
    
    wifi_service_init();

    /* temp: 当前分支开机不自动连接wifi，测试OTA时手动发起连接 */
    wifi_service_connect(DEFAULT_SSID, DEFAULT_PWD);
    /* temp：临时心跳测速任务 */
    xTaskCreate(bench_ota_stall_task, "bench_hb", 3072, NULL, BENCH_HB_PRIO, NULL);

    while (true) {
        LED_TOGGLE();
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}
