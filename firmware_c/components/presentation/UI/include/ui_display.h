#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_bt_defs.h"
#include "esp_err.h"

/**
 * @brief       显示任务支持的事件类型；新增消息无需新增投递函数
 */
typedef enum {
    UI_EVENT_IR,          /**< 红外按键 */
    UI_EVENT_BLE_WRITE,   /**< BLE 普通写入 */
    UI_EVENT_TEMP_NOTIFY, /**< 温度通知开关 */
    UI_EVENT_BLE_CONNECT, /**< BLE 连接状态 */
    UI_EVENT_AP3216C_DATA_UPDATED, /**< AP3216C 三项原始读数更新 */
    UI_EVENT_KEY, /**< 一次菜单按键动作（板载按键、BLE 或红外命令） */
    UI_EVENT_WIFI_SCAN_DONE,
    UI_EVENT_WIFI_SCAN_FAILED,
    UI_EVENT_WIFI_CONNECTED,
    UI_EVENT_WIFI_DISCONNECTED,
    UI_EVENT_WIFI_CONNECT_FAILED,
    // UI_EVENT_LED,
} ui_event_type_t;

/**
 * @brief       投递给 LCD 显示任务的事件参数
 * @note        按 type 填写对应的联合体成员；ui_post() 会在返回前复制所需数据。
 */
typedef struct {
    ui_event_type_t type; /**< 事件类型 */
    union {
        struct {
            uint8_t key;      /**< 红外按键值 */
            const char *name; /**< 按键名称，可为 NULL */
        } ir;
        struct {
            uint16_t handle;    /**< GATT 属性句柄 */
            const uint8_t *data; /**< 写入数据，len 为 0 时可为 NULL */
            uint16_t len;       /**< 原始写入长度 */
        } ble_write;
        struct {
            bool enabled; /**< 温度通知是否开启 */
        } temp_notify;
        struct {
            bool connected; /**< BLE 是否已连接 */
            esp_bd_addr_t remote_bda; /**< 远端 BLE 设备地址 */
        } ble_connect;
        struct {
            uint16_t ir;    /**< 红外原始读数 */
            uint16_t ps;    /**< 接近传感器原始读数 */
            uint16_t als;   /**< 环境光原始读数 */
        } ap3216c;
        struct {
            uint8_t code; /**< KEY0_PRES 至 KEY3_PRES */
        } key;
    } value;
} ui_event_t;

/**
 * @brief       创建 LCD 显示队列、按键中断任务与显示任务，之后仅由显示任务绘制 SPI LCD
 * @retval      ESP_OK：启动成功；ESP_ERR_INVALID_STATE：已启动；ESP_ERR_NO_MEM：资源不足；其他值：GPIO 中断配置失败
 */
esp_err_t ui_display_start(void);

/**
 * @brief       非阻塞地向 LCD 显示任务投递任意类型的事件
 * @param       event [in] 事件参数；函数会复制字符串及 BLE 数据，不保留指针
 * @retval      true：已入队；false：参数无效、队列尚未创建或队列已满
 * @note        仅负责投递，不在调用任务中绘制 LCD；不可从 ISR 调用。
 */
bool ui_post(const ui_event_t *event);

