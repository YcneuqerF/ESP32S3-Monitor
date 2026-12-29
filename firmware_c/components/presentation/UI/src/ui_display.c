#include "ui_display.h"

#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "home_display.h"
#include "lcd.h"
#include "menu_display.h"
#include "ota_service.h"
#include "pic_process.h"
#include "wifi_service.h"
#include "xl9555.h"

#include "esp_timer.h"
#define BENCH_LCD_ITERATIONS 10

#define UI_QUEUE_LENGTH 16
#define UI_WRITE_BYTES 18
#define UI_KEY_DEBOUNCE_MS 20
#define UI_LABEL_X 30
#define UI_VALUE_X 96
#define UI_VALUE_RIGHT 295
#define UI_ROW_HEIGHT 16
#define UI_IR_KEY_Y 62
#define UI_IR_NAME_Y 82
#define UI_BLE_WRITE_Y 134
#define UI_BLE_STATUS_Y 154
#define UI_BLE_ADDR_Y 174
#define UI_SENSOR_ALS_Y 70
#define UI_SENSOR_PS_Y 104
#define UI_SENSOR_IR_Y 138
#define UI_SENSOR_VALUE_WIDTH (6U * (UI_ROW_HEIGHT / 2U))

#define UI_WIFI_LIST_X        8U
#define UI_WIFI_LIST_Y        40U
#define UI_WIFI_ROW_STEP      15U
#define UI_WIFI_FONT_SIZE     12U
#define UI_WIFI_STATUS_Y      220U
#define UI_WIFI_STATUS_SIZE   16U

#define UI_WIFI_BOX_LEFT    4U  /* 选中框左边界 */
#define UI_WIFI_BOX_RIGHT    315U  /* 选中框右边界 */


/** @brief A queue entry owns its event data after the sender returns. */
typedef struct {
    ui_event_type_t type;
    union {
        struct {
            uint8_t key;
            char name[26];
        } ir;
        struct {
            uint16_t handle;
            uint16_t len;
            uint8_t data[UI_WRITE_BYTES];
        } ble_write;
        struct {
            bool enabled;
        } temp_notify;
        struct {
            bool connected;
            esp_bd_addr_t remote_bda;
        } ble_connect;
        struct {
            uint16_t ir;
            uint16_t ps;
            uint16_t als;
        } ap3216c;
        struct {
            uint8_t code;
        } key;
    } value;
} ui_queue_event_t;

/** @brief LCD pages managed by the single display task. */
typedef enum {
    UI_PAGE_HOME,
    UI_PAGE_MENU,
    UI_PAGE_RECEIVER,
    UI_PAGE_SENSOR,
    UI_PAGE_WIFI,
    UI_PAGE_OTA,
} ui_page_t;

/** @brief Latest telemetry is retained while its page is hidden. */
typedef struct {
    uint8_t ir_key;
    char ir_name[26];
    uint16_t write_handle;
    uint16_t write_len;
    uint8_t write_data[UI_WRITE_BYTES];
    bool notify_enabled;
    bool connected;
    esp_bd_addr_t remote_bda;
} ui_receiver_state_t;

/** @brief Latest valid AP3216C reading retained across page changes. */
typedef struct {
    uint16_t ir;
    uint16_t ps;
    uint16_t als;
    bool valid;
} ui_sensor_state_t;

typedef struct {
    wifi_ap_record_t aps[DEFAULT_SCAN_LIST_SIZE];
    uint16_t count;
    uint16_t selected;  /* 当前高亮的AP索引，0<=selected < count */
    bool scanning;      /* 正在扫描，等待 UI_EVENT_WIFI_SCAN_DONE/FAILED */
    bool scan_failed;   /* 最近一次扫描失败 */
    bool has_result;    /* 已至少完成过一次扫描 */
} ui_wifi_state_t;

/* 扫描结果约1.2KB，放到静态区去，避免占用ui_display任务栈 */
static ui_wifi_state_t wifi_state;

static const char *TAG = "UI_DISPLAY";
static QueueHandle_t ui_queue;
static TaskHandle_t ui_key_task_handle;

/* ---------- 性能测试 ---------- */

static void bench_lcd_once(void)
{
    int64_t t0 = esp_timer_get_time();
    lcd_clear(WHITE);
    int64_t t1 = esp_timer_get_time();
    lcd_fill(0, 0, lcd_self.width - 1, lcd_self.height - 1, LGRAY);
    int64_t t2 = esp_timer_get_time();
    lcd_show_string(10, 10, 300, 16, 16, "0123456789ABCDEF", BLACK);
    int64_t t3 = esp_timer_get_time();
    ESP_LOGI("BENCH", "clear=%lldus fill=%lldus str16=%lldus",
        (long long)(t1 - t0), (long long)(t2 - t1), (long long)(t3 - t2));
}

static void bench_lcd(void)
{
    int64_t clear_sum = 0, fill_sum = 0, str_sum = 0, rect_sum = 0;
    int64_t fill_max = 0;
    
    for (int i = 0; i < BENCH_LCD_ITERATIONS; ++i){
        int64_t t0 = esp_timer_get_time();
        lcd_clear(WHITE);
        int64_t t1 = esp_timer_get_time();
        lcd_fill(0, 0, lcd_self.width - 1, lcd_self.height - 1, LGRAY);
        int64_t t2 = esp_timer_get_time();
        lcd_show_string(10, 10, 300, 16, 16, "0123456789ABCDEF", BLACK);
        int64_t t3 = esp_timer_get_time();
        lcd_draw_rectangle(26, 42, 294, 66, DARKBLUE);
        int64_t t4 = esp_timer_get_time();

        clear_sum += t1 - t0;
        fill_sum  += t2 - t1;
        str_sum   += t3 - t2;
        rect_sum  += t4 - t3;
        if (t2 - t1 > fill_max){
            fill_max = t2 - t1;
        }
        ESP_LOGI("BENCH", "iter=%d clear=%lld fill=%lld str16=%lld rect=%lld us",
                 i, (long long)(t1 - t0), (long long)(t2 - t1),
                 (long long)(t3 - t2), (long long)(t4 - t3));

        /* 让出 CPU/喂看门狗，且不计入上面的耗时 */
        vTaskDelay(pdMS_TO_TICKS(10));
    }

    ESP_LOGI("BENCH", "avg clear=%lld fill=%lld str16=%lld rect=%lld us, fill_max=%lld us",
             (long long)(clear_sum / BENCH_LCD_ITERATIONS),
             (long long)(fill_sum / BENCH_LCD_ITERATIONS),
             (long long)(str_sum / BENCH_LCD_ITERATIONS),
             (long long)(rect_sum / BENCH_LCD_ITERATIONS),
             (long long)fill_max);    
}


/* ---------- 事件队列与页面状态 ---------- */

/** @brief Copy a producer's event into the display queue without blocking.
 * @param event display event to copy or process.
 * @retval true if queued; false for invalid input, unavailable queue, or full queue.
 * @note The event payload is copied before this function returns; sending never waits for queue space.
 */
bool ui_post(const ui_event_t *event)
{
    if (event == NULL || ui_queue == NULL) {
        return false;
    }

    ui_queue_event_t queued = {.type = event->type};
    switch (event->type) {
        case UI_EVENT_IR:
            queued.value.ir.key = event->value.ir.key;
            if (event->value.ir.name != NULL) {
                snprintf(queued.value.ir.name, sizeof(queued.value.ir.name), "%s",
                         event->value.ir.name);
            }
            break;
        case UI_EVENT_BLE_WRITE:
            queued.value.ble_write.handle = event->value.ble_write.handle;
            queued.value.ble_write.len = event->value.ble_write.len;
            if (queued.value.ble_write.len != 0 && event->value.ble_write.data == NULL) {
                return false;
            }
            size_t count = queued.value.ble_write.len < sizeof(queued.value.ble_write.data) ?
                           queued.value.ble_write.len : sizeof(queued.value.ble_write.data);
            if (count != 0) {
                memcpy(queued.value.ble_write.data, event->value.ble_write.data, count);
            }
            break;
        case UI_EVENT_TEMP_NOTIFY:
            queued.value.temp_notify.enabled = event->value.temp_notify.enabled;
            break;
        case UI_EVENT_BLE_CONNECT:
            queued.value.ble_connect.connected = event->value.ble_connect.connected;
            memcpy(queued.value.ble_connect.remote_bda, event->value.ble_connect.remote_bda,
                   sizeof(queued.value.ble_connect.remote_bda));
            break;
        case UI_EVENT_AP3216C_DATA_UPDATED:
            queued.value.ap3216c.ir = event->value.ap3216c.ir;
            queued.value.ap3216c.ps = event->value.ap3216c.ps;
            queued.value.ap3216c.als = event->value.ap3216c.als;
            break;
        case UI_EVENT_KEY:
            if (event->value.key.code < KEY0_PRES ||
                event->value.key.code > KEY3_PRES) {
                return false;
            }
            queued.value.key.code = event->value.key.code;
            break;
        /* 无负载事件：AP列表由UI收到事件后调用wifi_service_scan_snapshot() 拉取 */
        case UI_EVENT_WIFI_SCAN_DONE:
        case UI_EVENT_WIFI_SCAN_FAILED:
        case UI_EVENT_WIFI_CONNECTED:
        case UI_EVENT_WIFI_CONNECT_FAILED:
        case UI_EVENT_WIFI_DISCONNECTED:
            break;
        default:
            return false;
    }

    if (xQueueSend(ui_queue, &queued, 0) != pdPASS) {
        ESP_LOGW(TAG, "display queue full; event dropped");
        return false;
    }
    return true;
}

/** @brief Save the newest event values regardless of the visible page.
 * @param receiver latest retained receiver state.
 * @param sensor latest retained sensor state.
 * @param event display event to copy or process.
 * @retval no return value.
 */
static void ui_store_event(ui_receiver_state_t *receiver, ui_sensor_state_t *sensor,
                           const ui_queue_event_t *event)
{
    switch (event->type) {
        case UI_EVENT_IR:
            receiver->ir_key = event->value.ir.key;
            memcpy(receiver->ir_name, event->value.ir.name, sizeof(receiver->ir_name));
            break;
        case UI_EVENT_BLE_WRITE:
            receiver->write_handle = event->value.ble_write.handle;
            receiver->write_len = event->value.ble_write.len;
            memcpy(receiver->write_data, event->value.ble_write.data,
                   sizeof(receiver->write_data));
            break;
        case UI_EVENT_TEMP_NOTIFY:
            receiver->notify_enabled = event->value.temp_notify.enabled;
            break;
        case UI_EVENT_BLE_CONNECT:
            receiver->connected = event->value.ble_connect.connected;
            memcpy(receiver->remote_bda, event->value.ble_connect.remote_bda,
                   sizeof(receiver->remote_bda));
            break;
        case UI_EVENT_AP3216C_DATA_UPDATED:
            sensor->ir = event->value.ap3216c.ir;
            sensor->ps = event->value.ap3216c.ps;
            sensor->als = event->value.ap3216c.als;
            sensor->valid = true;
            break;
        case UI_EVENT_KEY:
            break;
        /* 无负载事件：扫描结果由 UI 收到通知后调用 wifi_service_scan_snapshot() 拉取 */
        case UI_EVENT_WIFI_SCAN_DONE:
        case UI_EVENT_WIFI_SCAN_FAILED:
        case UI_EVENT_WIFI_CONNECTED:
        case UI_EVENT_WIFI_CONNECT_FAILED:
        case UI_EVENT_WIFI_DISCONNECTED:
            break;        
        default:
            break;
    }
}

/* ---------- 红外与 BLE 接收页面 ---------- */

/** 
 * @brief Format the most recent BLE write as ASCII or hexadecimal.
 * @param state latest retained receiver state.
 * @param line destination text buffer.
 * @param capacity output buffer capacity in bytes.
 * @retval no return value.
 */
static void ui_format_ble_write(const ui_receiver_state_t *state, char *line, size_t capacity)
{
    size_t stored = state->write_len < sizeof(state->write_data) ?
                    state->write_len : sizeof(state->write_data);
    bool printable = stored != 0;
    for (size_t i = 0; i < stored; ++i) {
        if (state->write_data[i] < 0x20 || state->write_data[i] > 0x7e) {
            printable = false;
            break;
        }
    }
    if (printable) {
        snprintf(line, capacity, "%04X:%.*s%s", state->write_handle,
                 (int)stored, (const char *)state->write_data,
                 state->write_len > stored ? ".." : "");
        return;
    }
    int used = snprintf(line, capacity, "%04X:", state->write_handle);
    size_t shown = stored < 8 ? stored : 8;
    for (size_t i = 0; i < shown && used < (int)capacity; ++i) {
        used += snprintf(line + used, capacity - (size_t)used,
                         "%02X", state->write_data[i]);
    }
    if (state->write_len > shown && used < (int)capacity) {
        snprintf(line + used, capacity - (size_t)used, "..");
    }
}

/** @brief Draw the IR/BLE page from the retained receiver state.
 * @param state latest retained receiver state.
 * @retval no return value.
 */
static void ui_draw_receiver(const ui_receiver_state_t *state)
{
    char line[32];
    lcd_clear(WHITE);
    lcd_draw_rounded_border(BLACK, 4, 20);
    LCD_SHOW_TITLE_ON_2P4("ESP32-S3 Demo", DARKBLUE);
    lcd_fill(24, 36, 295, 36, LGRAY);
    lcd_show_string(UI_LABEL_X, 42, 120, 16, 16, "INFRARED", RED);
    lcd_show_string(UI_LABEL_X, UI_IR_KEY_Y, 64, 16, 16, "KEY:", RED);
    lcd_show_string(UI_LABEL_X, UI_IR_NAME_Y, 64, 16, 16, "SYMBOL:", RED);
    lcd_fill(24, 106, 295, 107, LGRAY);
    lcd_show_string(UI_LABEL_X, 114, 120, 16, 16, "BLUETOOTH", DARKBLUE);
    lcd_show_string(UI_LABEL_X, UI_BLE_WRITE_Y, 64, 16, 16, "WRITE:", RED);
    lcd_show_string(UI_LABEL_X, UI_BLE_STATUS_Y, 44, 16, 16, "NTF:", RED);
    lcd_show_string(138, UI_BLE_STATUS_Y, 48, 16, 16, "LINK:", RED);
    lcd_show_string(UI_LABEL_X, UI_BLE_ADDR_Y, 64, 16, 16, "ADDR:", RED);

    if (state->ir_name[0] != '\0') {
        snprintf(line, sizeof(line), "%u", (unsigned)state->ir_key);
        lcd_show_string(UI_VALUE_X, UI_IR_KEY_Y, 190, UI_ROW_HEIGHT, 16, line, BLUE);
        lcd_show_string(UI_VALUE_X, UI_IR_NAME_Y, 190, UI_ROW_HEIGHT, 16,
                        (char *)state->ir_name, BLUE);
    }
    if (state->write_len != 0) {
        ui_format_ble_write(state, line, sizeof(line));
        lcd_show_string(UI_VALUE_X, UI_BLE_WRITE_Y, 190, UI_ROW_HEIGHT, 16, line, BLUE);
    }
    lcd_show_string(76, UI_BLE_STATUS_Y, 54, UI_ROW_HEIGHT, 16,
                    state->notify_enabled ? "ON" : "OFF", BLUE);
    lcd_show_string(190, UI_BLE_STATUS_Y, 106, UI_ROW_HEIGHT, 16,
                    state->connected ? "Connected" : "Disconnected", BLUE);
    if (state->connected) {
        snprintf(line, sizeof(line), "%02X:%02X:%02X:%02X:%02X:%02X",
                 state->remote_bda[0], state->remote_bda[1], state->remote_bda[2],
                 state->remote_bda[3], state->remote_bda[4], state->remote_bda[5]);
        lcd_show_string(UI_VALUE_X, UI_BLE_ADDR_Y, UI_VALUE_RIGHT - UI_VALUE_X,
                        UI_ROW_HEIGHT, 16, line, BLUE);
    }
    lcd_show_string(40, 211, 240, 16, 16, "K0 BACK TO MENU", GRAY);
}

/** @brief Refresh only the receiver fields changed by an incoming event.
 * @param state latest retained receiver state.
 * @param type kind of receiver event that changed the display state.
 * @retval no return value.
 */
static void ui_draw_receiver_event(const ui_receiver_state_t *state,
                                   ui_event_type_t type)
{
    char line[32];
    switch (type) {
        case UI_EVENT_IR:
            snprintf(line, sizeof(line), "%u", (unsigned)state->ir_key);
            lcd_fill(UI_VALUE_X, UI_IR_KEY_Y, UI_VALUE_RIGHT,
                     UI_IR_KEY_Y + UI_ROW_HEIGHT - 1, WHITE);
            lcd_show_string(UI_VALUE_X, UI_IR_KEY_Y, 190, UI_ROW_HEIGHT, 16, line, BLUE);
            lcd_fill(UI_VALUE_X, UI_IR_NAME_Y, UI_VALUE_RIGHT,
                     UI_IR_NAME_Y + UI_ROW_HEIGHT - 1, WHITE);
            lcd_show_string(UI_VALUE_X, UI_IR_NAME_Y, 190, UI_ROW_HEIGHT, 16,
                            (char *)state->ir_name, BLUE);
            break;
        case UI_EVENT_BLE_WRITE:
            ui_format_ble_write(state, line, sizeof(line));
            lcd_fill(UI_VALUE_X, UI_BLE_WRITE_Y, UI_VALUE_RIGHT,
                     UI_BLE_WRITE_Y + UI_ROW_HEIGHT - 1, WHITE);
            lcd_show_string(UI_VALUE_X, UI_BLE_WRITE_Y, 190, UI_ROW_HEIGHT, 16, line, BLUE);
            break;
        case UI_EVENT_TEMP_NOTIFY:
            lcd_fill(76, UI_BLE_STATUS_Y, 130,
                     UI_BLE_STATUS_Y + UI_ROW_HEIGHT - 1, WHITE);
            lcd_show_string(76, UI_BLE_STATUS_Y, 54, UI_ROW_HEIGHT, 16,
                            state->notify_enabled ? "ON" : "OFF", BLUE);
            break;
        case UI_EVENT_BLE_CONNECT:
            lcd_fill(190, UI_BLE_STATUS_Y, UI_VALUE_RIGHT,
                     UI_BLE_STATUS_Y + UI_ROW_HEIGHT - 1, WHITE);
            lcd_show_string(190, UI_BLE_STATUS_Y, 106, UI_ROW_HEIGHT, 16,
                            state->connected ? "Connected" : "Disconnected", BLUE);
            lcd_fill(UI_VALUE_X, UI_BLE_ADDR_Y, UI_VALUE_RIGHT,
                     UI_BLE_ADDR_Y + UI_ROW_HEIGHT - 1, WHITE);
            if (state->connected) {
                snprintf(line, sizeof(line), "%02X:%02X:%02X:%02X:%02X:%02X",
                         state->remote_bda[0], state->remote_bda[1], state->remote_bda[2],
                         state->remote_bda[3], state->remote_bda[4], state->remote_bda[5]);
                lcd_show_string(UI_VALUE_X, UI_BLE_ADDR_Y, UI_VALUE_RIGHT - UI_VALUE_X,
                                UI_ROW_HEIGHT, 16, line, BLUE);
            }
            break;
        default:
            ESP_LOGW(TAG, "Unknown Event Occur");
            break;
    }
}

/* ---------- AP3216C 传感器页面 ---------- */

/** @brief Replace one sensor value without touching its label or other rows.
 * @param y top coordinate of the value row.
 * @param value raw sensor reading.
 * @param valid whether a reading has been received.
 * @retval no return value.
 */
static void ui_draw_sensor_value(uint16_t y, uint16_t value, bool valid)
{
    char line[16];
    lcd_fill(UI_VALUE_X, y, UI_VALUE_X + UI_SENSOR_VALUE_WIDTH - 1,
             y + UI_ROW_HEIGHT - 1, WHITE);
    if (valid) {
        snprintf(line, sizeof(line), "%u", (unsigned)value);
    } else {
        snprintf(line, sizeof(line), "--");
    }
    lcd_show_string(UI_VALUE_X, y, UI_SENSOR_VALUE_WIDTH, UI_ROW_HEIGHT,
                    UI_ROW_HEIGHT, line, BLUE);
}

/** @brief Refresh only AP3216C readings that changed.
 * @param state latest retained sensor state.
 * @param previous previously drawn state, or NULL when drawing a whole page.
 * @retval no return value.
 */
static void ui_draw_sensor_values(const ui_sensor_state_t *state,
                                  const ui_sensor_state_t *previous)
{
    if (previous == NULL || !previous->valid || previous->als != state->als) {
        ui_draw_sensor_value(UI_SENSOR_ALS_Y, state->als, state->valid);
    }
    if (previous == NULL || !previous->valid || previous->ps != state->ps) {
        ui_draw_sensor_value(UI_SENSOR_PS_Y, state->ps, state->valid);
    }
    if (previous == NULL || !previous->valid || previous->ir != state->ir) {
        ui_draw_sensor_value(UI_SENSOR_IR_Y, state->ir, state->valid);
    }
}

/** @brief Draw the AP3216C sensor page from the retained state.
 * @param state latest retained sensor state.
 * @retval no return value.
 */
static void ui_draw_sensor(const ui_sensor_state_t *state)
{
    lcd_clear(WHITE);
    LCD_SHOW_TITLE_ON_2P4("ALS / PS", DARKBLUE);
    lcd_fill(24, 42, 295, 43, LGRAY);
    lcd_show_string(UI_LABEL_X, UI_SENSOR_ALS_Y, UI_VALUE_X - UI_LABEL_X,
                    UI_ROW_HEIGHT, UI_ROW_HEIGHT, "ALS:", DARKBLUE);
    lcd_show_string(UI_LABEL_X, UI_SENSOR_PS_Y, UI_VALUE_X - UI_LABEL_X,
                    UI_ROW_HEIGHT, UI_ROW_HEIGHT, "PS:", DARKBLUE);
    lcd_show_string(UI_LABEL_X, UI_SENSOR_IR_Y, UI_VALUE_X - UI_LABEL_X,
                    UI_ROW_HEIGHT, UI_ROW_HEIGHT, "IR:", DARKBLUE);
    ui_draw_sensor_values(state, NULL);
    lcd_show_string(40, 211, 240, 16, 16, "K0 BACK TO MENU", GRAY);
}

/* ---------- WIFI 扫描与连接 ---------- */

/**
 * @brief 触发一次后台扫描并把UI状态设置为scanning
 * 
 */
static void ui_wifi_begin_scan(ui_wifi_state_t *state)
{
    if (state->scanning){
        return;
    }
    state->scanning = true;
    state->scan_failed = false;
    esp_err_t err = wifi_service_scan_start();
    if (err != ESP_OK){
        state->scanning = false;
        state->scan_failed = true;
        ESP_LOGW(TAG, "wifi scan start failed with: %s", esp_err_to_name(err));
    }
}

/**
 * @brief 绘制 WiFi 列表中的一行；active 为 true 时画选中框
 * @param state [in] WiFi 页面状态
 * @param index [in] AP 索引
 * @param active [in] 是否高亮
 * @retval 无
 */
static void ui_wifi_draw_row(const ui_wifi_state_t *state, uint16_t index, bool active)
{
    char line[48];
    char ssid[23];
    size_t len = 0;
    const uint16_t y = (uint16_t)(UI_WIFI_LIST_Y + index * UI_WIFI_ROW_STEP);

    /* 先清掉这一行（包括之前的选中框），再重画 */
    lcd_fill(UI_WIFI_BOX_LEFT, y - 1, UI_WIFI_BOX_RIGHT, y + UI_WIFI_FONT_SIZE, WHITE);
    if (active){
        lcd_draw_rectangle(UI_WIFI_BOX_LEFT, y - 1, UI_WIFI_BOX_RIGHT, y + UI_WIFI_FONT_SIZE, DARKBLUE);    
    }
    /* 字符库只有ASCII，把非可打印字节替换成'?'，并保证字符串以'\0'结尾 */
    for(size_t j = 0; j < sizeof(ssid) - 1 && state->aps[index].ssid[j] != '\0'; ++j){
        uint8_t c = state->aps[index].ssid[j];
        ssid[len++] = (c >= 0x20 && c<= 0x7E) ? (char)c : '?';
    }
    ssid[len] = '\0';
    if (len == 0){
        snprintf(ssid, sizeof(ssid), "(hidden)");
    }
    snprintf(line, sizeof(line), "%-22.22s %4d dBm", ssid, (int)state->aps[index].rssi);
    lcd_show_string(UI_WIFI_LIST_X,
                    y,
                    (uint16_t)(lcd_self.width - 2U * UI_WIFI_LIST_X),
                    UI_WIFI_FONT_SIZE, 
                    UI_WIFI_FONT_SIZE, 
                    line, 
                    active? DARKBLUE : BLACK);
}

/**
 * @brief 绘制wifi页面，按RSSI从强到弱列出扫描结果，结果个数为 DEFAULT_SCAN_LIST_SIZE
 */
static void ui_draw_wifi(const ui_wifi_state_t *state)
{
    const char *hint;

    lcd_clear(WHITE);
    LCD_SHOW_TITLE_ON_2P4("WIFI SETTING", DARKBLUE);
    lcd_fill(24,36,295,37, LGRAY);
    /**
     * 用户首次进来wifi页面，自动开始扫描，后续可以改成
     * 用户如果不是第一次进来，加载上一次的ap_info，如果用户要求重新扫描，则开始重新扫描
     */
    for (int i = 0; (i < state->count)&&(i < DEFAULT_SCAN_LIST_SIZE); ++i){
        ui_wifi_draw_row(state, i, i == state->selected);
    }
    if (state->count == 0 && !state->scanning){
        lcd_show_string(40, 110, 240, 16, 16, 
                        (char *)(state->scan_failed ? "Scan Failed" : "No AP found"),
                        state->scan_failed ? RED : BLACK);
    }
    if (state->scanning) {
        hint = "Scanning...           K0 BACK";
    } else if (state->scan_failed) {
        hint = "Scan failed  K2 RETRY  K0 BACK";
    } else {
        hint = "K2 RESCAN  K0 BACK";
    }
    lcd_show_string(8, UI_WIFI_STATUS_Y, 304, UI_WIFI_STATUS_SIZE,
                    UI_WIFI_STATUS_SIZE, (char *)hint, GRAY);

}

/**
 * @brief 上下移动选中项，只擦除并重画旧、新两行
 * @param state [in,out] WiFi 页面状态
 * @param delta [in] -1 向上，+1 向下
 * @retval 无
 */
static void ui_wifi_move_selection(ui_wifi_state_t *state, int delta)
{
    if (state->count == 0) return;

    const uint16_t previous = state->selected;
    int next = (int) state->selected + delta;
    if (next < 0) {
        next = (int) state->count - 1;
    }else if (next >= (int)state->count){
        next = 0;
    }
    if ((uint16_t)next == previous) return;

    state->selected = (uint16_t)next;
    ui_wifi_draw_row(state, previous, false);
    ui_wifi_draw_row(state, state->selected, true);
}


/* ---------- OTA 页面与下载进度 ---------- */

/* Only accept confirmation after the offer has actually been drawn. */
static ota_phase_t displayed_ota_phase;
static int displayed_ota_progress;

/**
 * @brief 只更新安装提示右侧的百分比，并记录本次显示的值
 */
static void ui_draw_ota_progress(int progress)
{
    char text[5]; // "100%" + \0
    if (progress >= 0 && progress <= 100){
        snprintf(text, sizeof(text), "%3u%%", (unsigned)progress);
    }else{
        snprintf(text, sizeof(text), " -- ");
    }
    
    lcd_show_string(176, 84, 32, 16, 16, text, BLACK);
    displayed_ota_progress = progress;
}

static void ui_draw_ota(void)
{
    ota_status_t snapshot = ota_service_status();
    char message[64];
    const char *hint = "K0 BACK";
    switch (snapshot.phase) {
    case OTA_CHECKING:
        snprintf(message, sizeof(message), "Checking for updates...");
        break;
    case OTA_AVAILABLE:
        snprintf(message, sizeof(message), "Version %lu available", snapshot.version);
        hint = "K2 INSTALL   K0 CANCEL";
        break;
    case OTA_INSTALLING:
        snprintf(message, sizeof(message), "Installing update:");
        hint = "K0 Back Be Sure to Keep power connected";
        break;
    case OTA_READY_TO_RESTART:
        snprintf(message, sizeof(message), "Version %lu ready to start", snapshot.version);
        hint = "K2 RESTART   K0 LATER";
        break;
    case OTA_UP_TO_DATE:
        snprintf(message, sizeof(message), "No newer version available, current version: %lu", snapshot.version);
        break;
    case OTA_FAILED:
        snprintf(message, sizeof(message), "%s", esp_err_to_name(snapshot.error));
        hint = "K2 RETRY   K0 BACK";
        break;
    default:
        snprintf(message, sizeof(message), "Ready");
        break;
    }
    lcd_clear(WHITE);
    LCD_SHOW_TITLE_ON_2P4("OTA UPDATE", DARKBLUE);
    lcd_show_string(24, 84, 280, 32, 16, message, BLACK);
    if (snapshot.phase == OTA_INSTALLING){
        ui_draw_ota_progress(snapshot.ota_update_progress);
    }
    lcd_show_string(24, 184, 280, 24, 16, (char *)hint, DARKBLUE);
    displayed_ota_phase = snapshot.phase;
    displayed_ota_progress = snapshot.ota_update_progress;
}

/* ---------- 页面绘制分发 ---------- */

/** @brief Draw the active page after a transition or visible data update.
 * @param page current LCD page, updated after a navigation key.
 * @param selected currently highlighted menu item.
 * @param receiver latest retained receiver state.
 * @param sensor latest retained sensor state.
 * @retval no return value.
 */
static void ui_draw_page(ui_page_t page, menu_item_t selected,
                         const ui_receiver_state_t *receiver,
                         const ui_sensor_state_t *sensor)
{
    switch (page) {
        case UI_PAGE_OTA: ui_draw_ota(); break;
        case UI_PAGE_WIFI: ui_draw_wifi(&wifi_state); break;
        case UI_PAGE_HOME: home_display_draw(); break;
        case UI_PAGE_MENU: menu_display_draw(selected); break;
        case UI_PAGE_RECEIVER: ui_draw_receiver(receiver); break;
        case UI_PAGE_SENSOR: ui_draw_sensor(sensor); break;
    }
}

/* ---------- 按键中断、消抖与菜单导航 ---------- */

/** @brief Wake the key task from the XL9555 interrupt callback.
 * @param arg key task handle registered with the XL9555 driver.
 * @retval no return value.
 */
static void IRAM_ATTR ui_key_interrupt_callback(void *arg)
{
    TaskHandle_t key_task = (TaskHandle_t)arg;
    BaseType_t higher_priority_woken = pdFALSE;
    vTaskNotifyGiveFromISR(key_task, &higher_priority_woken);
    if (higher_priority_woken == pdTRUE) {
        portYIELD_FROM_ISR();
    }
}

/** @brief Read the four active-low keys in one I2C transaction.
 * @param key receives KEY0_PRES through KEY3_PRES, or zero if none is pressed.
 * @retval ESP_OK on success; an ESP_ERR_* code on I2C failure.
 * @note Returns the first pressed key in KEY0-to-KEY3 priority order; this is a raw sample.
 */
static esp_err_t ui_read_key(uint8_t *key)
{
    uint8_t ports[2];
    esp_err_t err = xl9555_read_byte(ports, sizeof(ports));
    if (err != ESP_OK) {
        return err;
    }
    uint16_t ret = ports[1] << 8 | ports[0];
    *key = (ret & KEY0_IO) == 0 ? KEY0_PRES :
           (ret & KEY1_IO) == 0 ? KEY1_PRES :
           (ret & KEY2_IO) == 0 ? KEY2_PRES :
           (ret & KEY3_IO) == 0 ? KEY3_PRES : 0;
    return ESP_OK;
}

/** @brief Debounce XL9555 key changes and post one event per press.
 * @param arg FreeRTOS task argument (unused).
 * @retval no return value.
 * @note Reads the shared expander input only outside the GPIO ISR.
 */
static void ui_key_task(void *arg)
{
    (void)arg;
    while (true) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

        uint8_t first = 0;
        uint8_t second = 0;
        if (ui_read_key(&first) != ESP_OK || first == 0) {
            continue;
        }
        vTaskDelay(pdMS_TO_TICKS(UI_KEY_DEBOUNCE_MS));
        if (ui_read_key(&second) != ESP_OK || second != first) {
            continue;
        }

        ui_queue_event_t event = {
            .type = UI_EVENT_KEY,
            .value.key.code = second,
        };
        xQueueSendToFront(ui_queue, &event, portMAX_DELAY);

        /* A held key is not repeated; also observe release if its edge was missed. */
        unsigned released = 0;
        while (released < 2) {
            ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(UI_KEY_DEBOUNCE_MS));
            uint8_t current = 0;
            if (ui_read_key(&current) != ESP_OK) {
                released = 0;
                vTaskDelay(pdMS_TO_TICKS(100));
                continue;
            }
            released = current == 0 ? released + 1 : 0;
        }
    }
}

/** @brief Handle a debounced key press and redraw after navigation or selection changes.
 * @param key key code or key input value.
 * @param page current LCD page, updated after a navigation key.
 * @param selected currently highlighted menu item.
 * @param receiver latest retained receiver state.
 * @param sensor latest retained sensor state.
 * @retval no return value.
 */
static void ui_handle_key(uint8_t key, ui_page_t *page,
                          menu_item_t *selected, 
                          const ui_receiver_state_t *receiver,
                          const ui_sensor_state_t *sensor)
{
    if (*page == UI_PAGE_HOME) {
        // 如果当前页面是home界面，任意按键都会进入MENU界面
        *page = UI_PAGE_MENU;
    } else if (*page == UI_PAGE_MENU) {
        if (key == KEY3_PRES || key == KEY1_PRES){
            const menu_item_t previous = *selected;
            if (key == KEY3_PRES){
                *selected = (menu_item_t)((*selected + MENU_ITEM_COUNT - 1) % MENU_ITEM_COUNT);
            }else{
                *selected = (menu_item_t)((*selected + 1) % MENU_ITEM_COUNT);
            }
            /* 上下移动只更新旧、新两个选中项，不需要整个菜单页面重新画 */
            menu_display_update_selection(previous, *selected);
            return;
        }
        if (key == KEY0_PRES){
            *page = UI_PAGE_HOME;
        }else if (key == KEY2_PRES){
            if (*selected == MENU_ITEM_OTA){
                ota_service_check();
                *page = UI_PAGE_OTA;
            }else if (*selected == MENU_ITEM_WIFI){
                /* 上电后首次进入WIFI页面自动扫描；之后进入直接显示上一次的结果，按K2重新扫描 */
                if(!wifi_state.scanning && !wifi_state.has_result){
                    ui_wifi_begin_scan(&wifi_state);
                }
                *page = UI_PAGE_WIFI;
            }else{
                *page = *selected == MENU_ITEM_RECEIVER ? UI_PAGE_RECEIVER :
                    *selected == MENU_ITEM_SENSOR ? UI_PAGE_SENSOR : UI_PAGE_HOME;
            }
        }else{
            return;
        }

    }else if (*page == UI_PAGE_WIFI){
        // if (key == KEY0_PRES){
        //     *page = UI_PAGE_MENU;
        // }else if (key == KEY2_PRES){
        //     ui_wifi_begin_scan(&wifi_state);
        // }else{
        //     return;
        // }
        if (key == KEY3_PRES){
            /* 只改选中索引和两行像素，直接返回，不做整夜重画 */
            ui_wifi_move_selection(&wifi_state, -1);
            return;
        }else if (key == KEY1_PRES){
            ui_wifi_move_selection(&wifi_state, +1);
            return;
        }else if (key == KEY0_PRES){
            *page = UI_PAGE_MENU;
        }else if(key == KEY2_PRES){
            ui_wifi_begin_scan(&wifi_state);
        }else return;
    }else if (*page == UI_PAGE_OTA) {
        if (key == KEY0_PRES) {
            *page = UI_PAGE_MENU;
        } else if (key == KEY2_PRES && displayed_ota_phase == OTA_AVAILABLE) {
            ota_service_confirm();
        } else if (key == KEY2_PRES && displayed_ota_phase == OTA_READY_TO_RESTART) {
            ota_service_restart();
        } else if (key == KEY2_PRES && displayed_ota_phase == OTA_FAILED) {
            ota_service_check();
        } else {
            return;
        }
    } else if (key == KEY0_PRES) {
        *page = UI_PAGE_MENU;
    } else {
        return;
    }
    ui_draw_page(*page, *selected, receiver, sensor);
}

/* ---------- 显示任务与启动入口 ---------- */
    
/** @brief Own LCD drawing, queued data and page transitions.
 * @param arg FreeRTOS task argument (unused).
 * @retval no return value.
 * @note Debounced key events arrive from the separate key task.
 */
static void ui_display_task(void *arg)
{
    (void)arg;
    /* 把image分区只读挂载 */
    esp_err_t err = pic_process_init("images");
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "image partition unavailable; showing home text");
    }

    /* lcd 性能测试 */
    bench_lcd();

    ui_page_t page = UI_PAGE_HOME;   /* 设置当前页面为HOME界面 */
    menu_item_t selected = MENU_ITEM_RECEIVER;
    ui_receiver_state_t receiver = {0};
    ui_sensor_state_t sensor = {0};
    ui_draw_page(page, selected, &receiver, &sensor); /* 把首页画出来 */

    ui_queue_event_t event;
    /* 进入界面任务的循环 */
    while (true) {
        ota_status_t snapshot = ota_service_status();
        // if (page == UI_PAGE_OTA && 
        //     (ota_service_status().phase != displayed_ota_phase || ota_service_status().ota_update_progress >= 0)) {
        //     ui_draw_ota();
        // }
        if (page == UI_PAGE_OTA){
            if (snapshot.phase != displayed_ota_phase){
                // 阶段变化：重画整个OTA页面，记下实际画出的阶段和进度
                ui_draw_ota();

            }else if (snapshot.phase == displayed_ota_phase && snapshot.ota_update_progress != displayed_ota_progress){
                // 只有进度变化：重画百分比所在的小区域，更新displayed_ota_progress
                ui_draw_ota_progress(snapshot.ota_update_progress);
            }
        }

        TickType_t wait = page == UI_PAGE_OTA ? pdMS_TO_TICKS(150) : portMAX_DELAY;
        if (xQueueReceive(ui_queue, &event, wait) != pdPASS) {
            continue;
        }
        if (event.type == UI_EVENT_KEY) {
            BEEP_ONE_SHOT;
            const uint8_t code = event.value.key.code;
            const ui_page_t page_before = page;
            const int64_t t0 = esp_timer_get_time();
            ui_handle_key(event.value.key.code, &page, &selected, &receiver, &sensor);
            const int64_t dt = esp_timer_get_time() - t0;
            if (page_before == UI_PAGE_MENU && (code == KEY1_PRES || code == KEY3_PRES)){
                ESP_LOGI("BENCH", "menu_move = %lld us", (long long)dt);
            }
            continue;
        }
        if (event.type == UI_EVENT_WIFI_SCAN_DONE){
            wifi_state.count = (uint16_t)wifi_service_scan_snapshot(wifi_state.aps, DEFAULT_SCAN_LIST_SIZE);
            wifi_state.selected = 0;
            wifi_state.scanning = false;
            wifi_state.scan_failed = false;
            wifi_state.has_result = true;
            if (page == UI_PAGE_WIFI){
                ui_draw_wifi(&wifi_state);
            }
            continue;
        }
        if (event.type == UI_EVENT_WIFI_SCAN_FAILED){
            wifi_state.scanning = false;
            wifi_state.scan_failed = true;
            wifi_state.has_result = false;
            if (page == UI_PAGE_WIFI){
                ui_draw_wifi(&wifi_state);
            }
            continue;
        }

        if (event.type == UI_EVENT_WIFI_CONNECTED ||
            event.type == UI_EVENT_WIFI_CONNECT_FAILED ||
            event.type == UI_EVENT_WIFI_DISCONNECTED){
                /* 第4步再再这里更新WIFI页面状态并重画 
                 * 现在先消费掉，避免落入接收页绘制函数误报Unknown Event */
                ESP_LOGI(TAG, "WiFi connect event: %d", (int)event.type);
                continue;
            }

        const ui_sensor_state_t previous_sensor = sensor;
        ui_store_event(&receiver, &sensor, &event);
        if (page == UI_PAGE_RECEIVER &&
            event.type != UI_EVENT_AP3216C_DATA_UPDATED) {
            ui_draw_receiver_event(&receiver, event.type);
        } else if (page == UI_PAGE_SENSOR &&
                   event.type == UI_EVENT_AP3216C_DATA_UPDATED) {
            ui_draw_sensor_values(&sensor, &previous_sensor);
        }
    }
}

/** @brief Create the display queue, key interrupt task and LCD drawing task.
 * @retval ESP_OK on success; an ESP_ERR_* code on failure.
 */
esp_err_t ui_display_start(void)
{
    if (ui_queue != NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    ui_queue = xQueueCreate(UI_QUEUE_LENGTH, sizeof(ui_queue_event_t));
    if (ui_queue == NULL) {
        return ESP_ERR_NO_MEM;
    }
    esp_err_t err;
    if (xTaskCreate(ui_key_task, "ui_key", 3072, NULL, 6,
                    &ui_key_task_handle) != pdPASS) {
        err = ESP_ERR_NO_MEM;
        goto fail_queue;
    }
    err = xl9555_interrupt_register(ui_key_interrupt_callback, ui_key_task_handle);
    if (err != ESP_OK) {
        goto fail_key_task;
    }
    if (xTaskCreate(ui_display_task, "ui_display", 8192, NULL, 5, NULL) != pdPASS) {
        err = ESP_ERR_NO_MEM;
        goto fail_interrupt;
    }
    xTaskNotifyGive(ui_key_task_handle); /* Sample a key held before interrupt setup. */
    return ESP_OK;

fail_interrupt:
    xl9555_interrupt_unregister();
fail_key_task:
    vTaskDelete(ui_key_task_handle);
    ui_key_task_handle = NULL;
fail_queue:
    vQueueDelete(ui_queue);
    ui_queue = NULL;
    return err;
}
