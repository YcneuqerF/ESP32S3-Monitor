#include "ap3216c_ser.h"

#include <stdbool.h>
#include <stdint.h>

#include "ap3216c.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "ui_display.h"

#define AP3216C_SAMPLE_MS 500U
#define AP3216C_FIRST_SAMPLE_MS 150U
#define AP3216C_TASK_STACK_BYTES 3072U
#define AP3216C_TASK_PRIORITY 4U

static const char *TAG = "AP3216C_SER";
static TaskHandle_t sample_task_handle;

/**
 * @brief 周期读取传感器，成功时将三项原始读数投递给 UI。
 * @param arg FreeRTOS 任务参数，未使用。
 * @retval 无返回值。
 * @note 读取失败时保留 UI 上次的有效读数；每 20 次失败最多记录一次日志。
 */
static void ap3216c_sample_task(void *arg)
{
    (void)arg;
    uint32_t failures = 0;

    /* 等待启动后的第一轮 ALS/PS/IR 转换完成。 */
    vTaskDelay(pdMS_TO_TICKS(AP3216C_FIRST_SAMPLE_MS));

    while (true) {
        uint16_t ir = 0;
        uint16_t ps = 0;
        uint16_t als = 0;
        esp_err_t err = ap3216c_read_data(&ir, &ps, &als);
        if (err == ESP_OK) {
            failures = 0;
            const ui_event_t event = {
                .type = UI_EVENT_AP3216C_DATA_UPDATED,
                .value.ap3216c = {.ir = ir, .ps = ps, .als = als},
            };
            ui_post(&event);
        } else {
            if (failures++ % 20U == 0U) {
                ESP_LOGW(TAG, "sensor read failed: %s", esp_err_to_name(err));
            }
        }
        vTaskDelay(pdMS_TO_TICKS(AP3216C_SAMPLE_MS));
    }
}

/**
 * @brief 创建唯一的 AP3216C 采样任务。
 * @retval ESP_OK 启动成功；ESP_ERR_INVALID_STATE 已启动；ESP_ERR_NO_MEM 任务创建失败。
 */
esp_err_t ap3216c_start_ser(void)
{
    if (sample_task_handle != NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    if (xTaskCreate(ap3216c_sample_task, "ap3216c_sample",
                    AP3216C_TASK_STACK_BYTES, NULL, AP3216C_TASK_PRIORITY,
                    &sample_task_handle) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}
