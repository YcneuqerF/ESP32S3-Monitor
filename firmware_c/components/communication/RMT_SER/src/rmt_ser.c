#include "rmt_ser.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "rmt_nec_rx.h"
#include "ui_display.h"
#include "xl9555.h"

#define RMT_SER_TASK_STACK_BYTES 3072U
#define RMT_SER_TASK_PRIORITY 4U

static const char *TAG = "RMT_SER";
static TaskHandle_t receive_task_handle;

/**
 * @brief 把原遥控器命令反码映射为界面显示名称。
 * @param key [in] NEC 命令的高字节。
 * @retval 对应的静态名称；未知按键返回 NULL。
 */
static const char *key_name(uint8_t key)
{
    static const struct {
        uint8_t key;
        const char *name;
    } names[] = {
        {0xBA, "POWER"}, {0xB9, "UP"}, {0xB8, "ALIENTEK"},
        {0xBB, "BACK"}, {0xBF, "PLAY/PAUSE"}, {0xBC, "FORWARD"},
        {0xF8, "vol-"}, {0xEA, "DOWN"}, {0xF6, "vol+"},
        {0xE9, "1"}, {0xE6, "2"}, {0xF2, "3"},
        {0xF3, "4"}, {0xE7, "5"}, {0xA1, "6"},
        {0xF7, "7"}, {0xE3, "8"}, {0xA5, "9"},
        {0xBD, "0"}, {0xB5, "DELETE"},
    };
    for (size_t index = 0; index < sizeof(names) / sizeof(names[0]); ++index) {
        if (names[index].key == key) {
            return names[index].name;
        }
    }
    return NULL;
}

/**
 * @brief 把四个红外按键映射为现有的板载菜单键。
 * @param key [in] NEC 命令的高字节。
 * @retval KEY0_PRES 至 KEY3_PRES；不参与菜单操作的键返回 0。
 */
static uint8_t menu_key_for_ir(uint8_t key)
{
    switch (key) {
    case 0xB9: return KEY3_PRES; /* UP */
    case 0xEA: return KEY1_PRES; /* DOWN */
    case 0xB5: return KEY0_PRES; /* DELETE / 返回 */
    case 0xBF: return KEY2_PRES; /* PLAY/PAUSE / 确认 */
    default: return 0;
    }
}

/**
 * @brief 等待红外帧，更新接收界面并把指定按键转为菜单事件。
 * @param arg [in] FreeRTOS 任务参数，未使用。
 * @retval 无返回值。
 * @note NEC 长按重复帧不再次触发菜单操作或蜂鸣器。
 */
static void rmt_ser_task(void *arg)
{
    (void)arg;
    while (true) {
        rmt_nec_frame_t frame;
        const esp_err_t err = rmt_nec_rx_read(&frame);
        if (err == ESP_ERR_INVALID_RESPONSE || err == ESP_ERR_NOT_FOUND) {
            continue;
        }
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "RMT receive failed: %s", esp_err_to_name(err));
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }
        if (frame.repeat) {
            continue;
        }

        /* 原遥控器表使用 16 位 NEC 命令的高字节（低字节的反码）。 */
        const uint8_t key = (uint8_t)(frame.command >> 8U);
        const ui_event_t event = {
            .type = UI_EVENT_IR,
            .value.ir = {.key = key, .name = key_name(key)},
        };
        const uint8_t menu_key = menu_key_for_ir(key);
        if (menu_key != 0U) {
            /* 先投递菜单键，队列空间不足时优先保留操作；UI 任务鸣叫一次。 */
            ui_post(&(ui_event_t){
                .type = UI_EVENT_KEY,
                .value.key.code = menu_key,
            });
        }
        const bool posted_ir = ui_post(&event);
        if (menu_key == 0U && posted_ir) {
            BEEP_ONE_SHOT;
        }
        ESP_LOGI(TAG, "IR address=%04X command=%04X key=%02X",
                 frame.address, frame.command, key);
    }
}

esp_err_t rmt_ser_start(void)
{
    if (receive_task_handle != NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    if (xTaskCreate(rmt_ser_task, "rmt_receive", RMT_SER_TASK_STACK_BYTES,
                    NULL, RMT_SER_TASK_PRIORITY, &receive_task_handle) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}
