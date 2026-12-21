/*
 * SPDX-FileCopyrightText: 2021-2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Unlicense OR CC0-1.0
 */

/****************************************************************************
*
* This demo showcases creating a GATT database using a predefined attribute table.
* It acts as a GATT server and can send adv data, be connected by client.
* Run the gatt_client demo, the client demo will automatically connect to the gatt_server_service_table demo.
* Client demo will enable GATT server's notify after connection. The two devices will then exchange
* data.
*
****************************************************************************/

/* 本demo中，ESP32S3开发板作是从机角色 */

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_system.h"
#include "esp_log.h"
#include "esp_log_buffer.h"
#include "esp_gap_ble_api.h"
#include "esp_gatts_api.h"
#include "esp_bt_main.h"
#include "esp_bt_device.h"
#include "ble_gatt.h"
#include "telemetry_service.h"
#include "esp_gatt_common_api.h"
#include "ble_command.h"
#include "led.h"
#include "ui_display.h"

#define GATTS_TABLE_TAG "GATTS_TABLE_DEMO"

#define PROFILE_NUM                 1
#define PROFILE_APP_IDX             0
#define ESP_APP_ID                  0x55
#define SAMPLE_DEVICE_NAME          "BLUETOOTH DEMO"  /* 广播名称 */
#define SVC_INST_ID                 0
#define GATTS_DEMO_CHAR_VAL_LEN_MAX 500
#define GATTS_COMMAND_CHAR_VAL_LEN_MAX 16
#define PREPARE_BUF_MAX_SIZE        1024
#define CHAR_DECLARATION_SIZE       (sizeof(uint8_t))

#define ADV_CONFIG_FLAG             (1 << 0)
#define SCAN_RSP_CONFIG_FLAG        (1 << 1)

/**
 * @brief GATT 长写入的临时缓存环境
 * @note Prepare Write 分片暂存在 prepare_buf 中，Execute Write 后释放缓存。
 */
typedef struct {
    uint8_t                 *prepare_buf; /**< 分片写入数据的缓存地址，未分配时为 NULL */
    int                     prepare_len; /**< 已接收的分片数据总长度 */
} prepare_type_env_t;

static uint8_t adv_config_done = 0;
uint16_t heart_rate_handle_table[HRS_IDX_NB];
static prepare_type_env_t prepare_write_env;
static uint8_t service_uuid[16] = {0xfb, 0x34, 0x9b, 0x5f, 0x80, 0x00, 0x00, 0x80, 0x00, 0x10, 0x00, 0x00, 0xFF, 0x00, 0x00, 0x00,};    /* UUID数组是一个128位的UUID，但通常我们只使用其中的16位部分，并以小端方式存储 */
static TaskHandle_t temp_task_handle = NULL;
static bool temp_notification_enabled = false;

/* 
用来保护短小临界区的自旋锁，使用于两个CPU核心可能同时访问数据的情况
这里把锁初始化成未被占用，保护的是temp_notification_enable和temp_task_handle两个变量
因为BLE事件回调会修改他们，温度任务也会读取或清空它们
从portENTER_CRITICAL(&temp_task_lock) 到 portEXIT_CRITICAL(&temp_task_lock) 之间，
这两个执行路径不能同时修改这些状态。
*/
static portMUX_TYPE temp_task_lock = portMUX_INITIALIZER_UNLOCKED; // 静态分配
// portMUX_TYPE *temp_task_lock = malloc(sizeof(portMUX_TYPE)); // 动态分配
// portMUX_INITIALIZE(temp_task_lock);

/** 
 * @brief 广播数据
 * @note 附加数据的长度必须小于 31 个字节
*/
static esp_ble_adv_data_t adv_data = {
    .set_scan_rsp        = false,
    .include_name        = true,
    .include_txpower     = true,
    .min_interval        = 0x0006, /* 从机连接的最小间隔时间，单位为毫秒，该值 = 最小间隔时间 * 1.25 */
    .max_interval        = 0x0010, /* 从机连接的最大间隔时间，单位为毫秒，该值 = 最大间隔时间 * 1.25 */
    .appearance          = 0x00,
    .manufacturer_len    = 0,
    .p_manufacturer_data = NULL, 
    .service_data_len    = 0,
    .p_service_data      = NULL,
    .service_uuid_len    = sizeof(service_uuid),
    .p_service_uuid      = service_uuid,
    .flag = (ESP_BLE_ADV_FLAG_GEN_DISC | ESP_BLE_ADV_FLAG_BREDR_NOT_SPT),
};

/**
 * @brief 扫描响应数据 
 */ 
static esp_ble_adv_data_t scan_rsp_data = {
    .set_scan_rsp        = true,
    .include_name        = true,
    .include_txpower     = true,
    .min_interval        = 0x0006,
    .max_interval        = 0x0010,
    .appearance          = 0x00,
    .manufacturer_len    = 0,
    .p_manufacturer_data = NULL, 
    .service_data_len    = 0,
    .p_service_data      = NULL,
    .service_uuid_len    = sizeof(service_uuid),
    .p_service_uuid      = service_uuid,
    .flag = (ESP_BLE_ADV_FLAG_GEN_DISC | ESP_BLE_ADV_FLAG_BREDR_NOT_SPT),
};
/**
 * @brief 广播参数
 */
static esp_ble_adv_params_t adv_params = {
    .adv_int_min         = 0x20,
    .adv_int_max         = 0x40,
    .adv_type            = ADV_TYPE_IND,
    .own_addr_type       = BLE_ADDR_TYPE_PUBLIC,
    .channel_map         = ADV_CHNL_ALL,
    .adv_filter_policy   = ADV_FILTER_ALLOW_SCAN_ANY_CON_ANY,
};

/**
 * @brief 单个 GATTS 应用配置文件的回调和运行状态
 * @note 当前仅 gatts_cb、gatts_if 和发送通知时使用的 conn_id 被代码读取；
 *       其余字段保留自示例结构体，当前没有赋值或使用。
 */
/**
 * @brief 保存 GATT 配置文件的回调、接口和连接相关句柄。
 */
struct gatts_profile_inst {
    esp_gatts_cb_t gatts_cb;       /**< 此配置文件的事件处理函数 */
    uint16_t gatts_if;             /**< 应用注册成功后获得的 GATTS 接口 */

    uint16_t app_id;               /**< 应用 ID，当前未使用 */
    uint16_t conn_id;              /**< 通知发送所用的连接 ID，当前连接回调未赋值 */
    uint16_t service_handle;       /**< 服务句柄，当前未使用 */
    esp_gatt_srvc_id_t service_id; /**< 服务标识，当前未使用 */
    uint16_t char_handle;          /**< 特征句柄，当前未使用 */
    esp_bt_uuid_t char_uuid;       /**< 特征 UUID，当前未使用 */
    esp_gatt_perm_t perm;          /**< 属性访问权限，当前未使用 */
    esp_gatt_char_prop_t property; /**< 特征属性，当前未使用 */
    uint16_t descr_handle;         /**< 描述符句柄，当前未使用 */
    esp_bt_uuid_t descr_uuid;      /**< 描述符 UUID，当前未使用 */
};

static void gatts_profile_event_handler(esp_gatts_cb_event_t event,esp_gatt_if_t gatts_if, esp_ble_gatts_cb_param_t *param);

/* 当前只有一个 GATTS 配置文件，注册成功前 gatts_if 为 ESP_GATT_IF_NONE。 */
static struct gatts_profile_inst heart_rate_profile_tab[PROFILE_NUM] = {
    [PROFILE_APP_IDX] = {
        .gatts_cb = gatts_profile_event_handler,
        .gatts_if = ESP_GATT_IF_NONE,       /* 没有获取到 gatt_if，所以初始值设为 0xff */
    },
};

/* Service */
static const uint16_t GATTS_SERVICE_UUID_TEST      = 0x00FF;
static const uint16_t GATTS_CHAR_UUID_TEST_LED     = 0XFF01;
static const uint16_t GATTS_CHAR_UUID_TEST_TEMP    = 0xFF02;
static const uint16_t GATTS_CHAR_UUID_COMMAND      = 0xFF03;

static const uint16_t primary_service_uuid         = ESP_GATT_UUID_PRI_SERVICE;
static const uint16_t character_declaration_uuid   = ESP_GATT_UUID_CHAR_DECLARE;
static const uint16_t character_client_config_uuid = ESP_GATT_UUID_CHAR_CLIENT_CONFIG;
static const uint8_t char_prop_read_write          = ESP_GATT_CHAR_PROP_BIT_WRITE | ESP_GATT_CHAR_PROP_BIT_READ;
static const uint8_t char_prop_write               = ESP_GATT_CHAR_PROP_BIT_WRITE;
static const uint8_t char_prop_read_notify         = ESP_GATT_CHAR_PROP_BIT_READ | ESP_GATT_CHAR_PROP_BIT_NOTIFY; // 有ESP_GATT_CHAR_PROP_BIT_NOTIFY 监听才有数据回显
// static const uint8_t char_prop_read_write_notify   = ESP_GATT_CHAR_PROP_BIT_WRITE | ESP_GATT_CHAR_PROP_BIT_READ | ESP_GATT_CHAR_PROP_BIT_NOTIFY;
static const uint8_t heart_measurement_ccc[2]      = {0x00, 0x00};
static const uint8_t led_value[1]                  = {0x00}; /* LED电平 */
static const uint8_t temp_value[1]                 = {0x00}; /* 温度值 */
static const uint8_t command_value[1]              = {0x00}; /* 写入专用特征的初始存储 */

/**
 * @brief 自定义服务 0x00FF 的静态 GATT 属性数据库
 * @details 数组中的每个 esp_gatts_attr_db_t 元素描述一个 GATT 属性，包括
 *          响应方式、UUID、访问权限、最大长度、当前长度和初始值。
 *          IDX_* 枚举值既是数组下标，也用于匹配建表后返回的属性句柄。
 * @note 本数组只是建表模板，不保存运行时句柄。调用
 *       esp_ble_gatts_create_attr_tab() 后，协议栈为各属性分配句柄，并通过
 *       ESP_GATTS_CREAT_ATTR_TAB_EVT 返回与本数组顺序对应的句柄数组。
 */
static const esp_gatts_attr_db_t gatt_db[HRS_IDX_NB] =
{
    /* 服务声明 */ 
    [IDX_SVC] =
    {
        {ESP_GATT_AUTO_RSP},  // 协议栈自动响应 attr_control决定读写请求由谁响应
        {   
            ESP_UUID_LEN_16,                        /* UUID长度 */
            (uint8_t *)&primary_service_uuid,       /* UUID地址 */
            ESP_GATT_PERM_READ,                     /* 读写权限 */
            sizeof(uint16_t),                       /* 属性值最大长度 */
            sizeof(GATTS_SERVICE_UUID_TEST),        /* 属性值当前长度 */
            (uint8_t *)&GATTS_SERVICE_UUID_TEST     /* 属性初始值地址 */
        }
    },

    /**  
     * LED特征说明 
     * 告诉客户端：
     * 1.这是一个 Characteristic
     * 2.支持哪些操作，例如 Read、Write、Notify
     * 3.后面的特征值对应什么 UUID
     * 客户端通常只读取这个属性，不向它写入业务数据
     */
    [IDX_CHAR_LED] =
    {{ESP_GATT_AUTO_RSP}, {ESP_UUID_LEN_16, (uint8_t *)&character_declaration_uuid, ESP_GATT_PERM_READ, 
     CHAR_DECLARATION_SIZE, CHAR_DECLARATION_SIZE, (uint8_t *)&char_prop_read_write}},

    /* LED特征值 */
    [IDX_CHAR_VAL_LED] =
    {{ESP_GATT_AUTO_RSP}, {ESP_UUID_LEN_16, (uint8_t *)&GATTS_CHAR_UUID_TEST_LED, ESP_GATT_PERM_READ | ESP_GATT_PERM_WRITE, // 允许用户设备读写LED值
     GATTS_DEMO_CHAR_VAL_LEN_MAX, sizeof(led_value), (uint8_t *)led_value}},

    /* 芯片温度特征说明 */
    [IDX_CHAR_TEMP] =
    {{ESP_GATT_AUTO_RSP}, {ESP_UUID_LEN_16, (uint8_t *)&character_declaration_uuid, ESP_GATT_PERM_READ, 
     CHAR_DECLARATION_SIZE, CHAR_DECLARATION_SIZE, (uint8_t *)&char_prop_read_notify}},

    /* 芯片温度特征值 */
    [IDX_CHAR_VAL_TEMP] =
    {{ESP_GATT_AUTO_RSP}, {ESP_UUID_LEN_16, (uint8_t *)&GATTS_CHAR_UUID_TEST_TEMP, ESP_GATT_PERM_READ, 
     GATTS_DEMO_CHAR_VAL_LEN_MAX, sizeof(temp_value), (uint8_t *)temp_value}},

    /* 客户端特征配置描述符  0x2902 */
    [IDX_CHAR_CFG_TEMP] =
    {{ESP_GATT_AUTO_RSP}, {ESP_UUID_LEN_16, (uint8_t *)&character_client_config_uuid, ESP_GATT_PERM_READ | ESP_GATT_PERM_WRITE, 
     sizeof(uint16_t), sizeof(heart_measurement_ccc), (uint8_t *)heart_measurement_ccc}},
    // IDX_CHAR_CFG_TEMP 必须有，用户才能通过notify来订阅数据，查看到数据
    /*
    CCCD的值按低字节在前解释
    在手机上开启通知时，可以看到LCD上显示002D:0100，这里01是低字节，00是高字节，
    所以在后边处理cccd的函数中重新组合了判断是否是0001
    */

    /* FF03 控制命令：写入 ASCII 文本，不支持读取或通知。 */
    [IDX_CHAR_COMMAND] =
    {{ESP_GATT_AUTO_RSP}, {ESP_UUID_LEN_16, (uint8_t *)&character_declaration_uuid,
     ESP_GATT_PERM_READ, CHAR_DECLARATION_SIZE, CHAR_DECLARATION_SIZE,
     (uint8_t *)&char_prop_write}},
     
    [IDX_CHAR_VAL_COMMAND] =
    {{ESP_GATT_RSP_BY_APP}, {ESP_UUID_LEN_16, (uint8_t *)&GATTS_CHAR_UUID_COMMAND,
     ESP_GATT_PERM_WRITE, GATTS_COMMAND_CHAR_VAL_LEN_MAX, 0,
     (uint8_t *)command_value}},
};

/**
 * @brief 处理 BLE GAP 事件，包括广播配置、广播状态和连接参数更新
 * @param event GAP 事件类型
 * @param param 事件参数，不同事件对应不同的联合体成员
 * @retval 无
 * @note 广播数据和扫描响应都完成配置后，才开始广播。
 */
static void gap_event_handler(esp_gap_ble_cb_event_t event, esp_ble_gap_cb_param_t *param)
{
    switch (event) {
        case ESP_GAP_BLE_ADV_DATA_SET_COMPLETE_EVT:
            adv_config_done &= (~ADV_CONFIG_FLAG); // 清除完成标志
            if (adv_config_done == 0){
                esp_ble_gap_start_advertising(&adv_params);
            }
            break;
        case ESP_GAP_BLE_SCAN_RSP_DATA_SET_COMPLETE_EVT:
            adv_config_done &= (~SCAN_RSP_CONFIG_FLAG); // 清除完成标志
            if (adv_config_done == 0){
                esp_ble_gap_start_advertising(&adv_params);
            }
            break;
        case ESP_GAP_BLE_ADV_START_COMPLETE_EVT:
            if (param->adv_start_cmpl.status != ESP_BT_STATUS_SUCCESS) {
                ESP_LOGE(GATTS_TABLE_TAG, "advertising start failed");
            }else{
                ESP_LOGI(GATTS_TABLE_TAG, "advertising start successfully");
            }
            break;
        case ESP_GAP_BLE_ADV_STOP_COMPLETE_EVT:
            if (param->adv_stop_cmpl.status != ESP_BT_STATUS_SUCCESS) {
                ESP_LOGE(GATTS_TABLE_TAG, "Advertising stop failed");
            }
            else {
                ESP_LOGI(GATTS_TABLE_TAG, "Stop adv successfully");
            }
            break;
        case ESP_GAP_BLE_UPDATE_CONN_PARAMS_EVT:
            ESP_LOGI(GATTS_TABLE_TAG, "update connection params status = %d, conn_int = %d, latency = %d, timeout = %d",
                  param->update_conn_params.status,
                  param->update_conn_params.conn_int,
                  param->update_conn_params.latency,
                  param->update_conn_params.timeout);
            break;
        default:
            break;
    }
}

/**
 * @brief 处理 GATT Prepare Write 分片并暂存写入数据
 * @param gatts_if 当前 GATTS 接口，用于发送写入响应
 * @param prepare_write_env 长写入缓存环境
 * @param param 写入事件参数，包含偏移量、长度和数据
 * @retval 无
 * @note 检查缓存边界，按需分配缓存并复制分片；需要响应时发送写入响应。
 */
static void example_prepare_write_event_env(esp_gatt_if_t gatts_if, prepare_type_env_t *prepare_write_env, esp_ble_gatts_cb_param_t *param)
{
    ESP_LOGI(GATTS_TABLE_TAG, "prepare write, handle = %d, value len = %d", param->write.handle, param->write.len);
    esp_gatt_status_t status = ESP_GATT_OK;
    if (param->write.offset > PREPARE_BUF_MAX_SIZE) {
        status = ESP_GATT_INVALID_OFFSET;
    } else if ((param->write.offset + param->write.len) > PREPARE_BUF_MAX_SIZE) {
        status = ESP_GATT_INVALID_ATTR_LEN;
    }
    if (status == ESP_GATT_OK && prepare_write_env->prepare_buf == NULL) {
        prepare_write_env->prepare_buf = (uint8_t *)malloc(PREPARE_BUF_MAX_SIZE * sizeof(uint8_t));
        prepare_write_env->prepare_len = 0;
        if (prepare_write_env->prepare_buf == NULL) {
            ESP_LOGE(GATTS_TABLE_TAG, "%s, Gatt_server prep no mem", __func__);
            status = ESP_GATT_NO_RESOURCES;
        }
    }

    /* 当参数“param->write.need_rsp”为真时发送响应。 */
    if (param->write.need_rsp){
        esp_gatt_rsp_t *gatt_rsp = (esp_gatt_rsp_t *)malloc(sizeof(esp_gatt_rsp_t));
        if (gatt_rsp != NULL){
            gatt_rsp->attr_value.len = param->write.len;
            gatt_rsp->attr_value.handle = param->write.handle;
            gatt_rsp->attr_value.offset = param->write.offset;
            gatt_rsp->attr_value.auth_req = ESP_GATT_AUTH_REQ_NONE;
            memcpy(gatt_rsp->attr_value.value, param->write.value, param->write.len);
            esp_err_t response_err = esp_ble_gatts_send_response(gatts_if, param->write.conn_id, param->write.trans_id, status, gatt_rsp);
            if (response_err != ESP_OK) {
               ESP_LOGE(GATTS_TABLE_TAG, "Send response error");
            }
            free(gatt_rsp);
        }else{
            ESP_LOGE(GATTS_TABLE_TAG, "%s, malloc failed", __func__);
            status = ESP_GATT_NO_RESOURCES;
        }
    }
    if (status != ESP_GATT_OK){
        return;
    }
    // 最后数据会被暂存入prepare_buf
    memcpy(prepare_write_env->prepare_buf + param->write.offset,param->write.value,param->write.len);
    prepare_write_env->prepare_len += param->write.len;
}

/**
 * @brief 处理 GATT Execute Write 并清理长写入缓存
 * @param prepare_write_env 长写入缓存环境
 * @param param 执行写入事件参数，包含执行或取消标志
 * @retval 无
 * @note 当前执行时只打印缓存内容，没有将其写入对应属性或控制 LED。
 */
static void example_exec_write_event_env(prepare_type_env_t *prepare_write_env, esp_ble_gatts_cb_param_t *param){
    if (param->exec_write.exec_write_flag == ESP_GATT_PREP_WRITE_EXEC && prepare_write_env->prepare_buf){
        ESP_LOG_BUFFER_HEX(GATTS_TABLE_TAG, prepare_write_env->prepare_buf, prepare_write_env->prepare_len);
    }else{
        ESP_LOGI(GATTS_TABLE_TAG,"ESP_GATT_PREP_WRITE_CANCEL");
    }
    if (prepare_write_env->prepare_buf) {
        free(prepare_write_env->prepare_buf);
        prepare_write_env->prepare_buf = NULL;
    }
    prepare_write_env->prepare_len = 0;
}

/**
 * @brief 周期性生成模拟温度并向已订阅的客户端发送 Notify
 * @param arg FreeRTOS 任务参数，当前未使用
 * @retval 无
 * @note 每 2 秒检查一次订阅状态；取消订阅或断开连接后自行退出。
 */
static void temperature_task(void *arg)
{
    while (true) {
        vTaskDelay(pdMS_TO_TICKS(2000));
        /* 检查和清空句柄必须一起完成，避免重新订阅时丢失任务。 */
        portENTER_CRITICAL(&temp_task_lock);
        if (!temp_notification_enabled) {
            temp_task_handle = NULL;
            portEXIT_CRITICAL(&temp_task_lock);
            break;
        }
        portEXIT_CRITICAL(&temp_task_lock);

        uint8_t temperature = 20 + (rand() % 11); /* 20-30°C */
        // ESP_LOGI(GATTS_TABLE_TAG, "Sending temperature: %d°C", temperature);
            
        /* 更新特征值并发送通知 */
        esp_ble_gatts_set_attr_value(heart_rate_handle_table[IDX_CHAR_VAL_TEMP], 
                                     sizeof(temperature), 
                                     &temperature);
        esp_ble_gatts_send_indicate(heart_rate_profile_tab[0].gatts_if, 
                                    heart_rate_profile_tab[0].conn_id,
                                    heart_rate_handle_table[IDX_CHAR_VAL_TEMP], 
                                    sizeof(temperature), 
                                    &temperature, 
                                    false); // false stand for no need for confirmation
    }

    ESP_LOGI(GATTS_TABLE_TAG, "Temperature task exiting");
    // vTaskDelete传入NULL表示删除调用它的当前任务
    vTaskDelete(NULL);
}

/**
 * @brief 处理 LED 特征值的写入并记录请求的状态。
 * @param param [in] 包含写入句柄和值的 GATTS 事件参数。
 * @retval 无。
 */
static void handle_led_write(const esp_ble_gatts_cb_param_t *param)
{
    // 不符合句柄，直接返回
    if (param->write.handle != heart_rate_handle_table[IDX_CHAR_VAL_LED]) {
        return;
    }

    if (param->write.len < 1) {
        ESP_LOGW(GATTS_TABLE_TAG, "LED write value is empty");
        return;
    }

    ESP_LOGI(GATTS_TABLE_TAG, "LED write: 0x%x", param->write.value[0]);
    if (param->write.value[0] == '0') {
        ESP_LOGI(GATTS_TABLE_TAG, "LED off");
        // LED(1); /* 关闭 LED */
    } else if (param->write.value[0] == '1') {
        ESP_LOGI(GATTS_TABLE_TAG, "LED on");
        // LED(0); /* 开启 LED */
    } else {
        ESP_LOGW(GATTS_TABLE_TAG, "unsupported LED value: 0x%x", param->write.value[0]);
    }
}

/**
 * @brief 处理温度特征的通知订阅和取消订阅。
 * @param param [in] 包含描述符句柄和值的 GATTS 事件参数。
 * @retval 无。
 */
static void handle_temperature_cccd_write(const esp_ble_gatts_cb_param_t *param)
{
    // 不符合句柄以及长度不符合，直接返回
    if (param->write.handle != heart_rate_handle_table[IDX_CHAR_CFG_TEMP] ||
        param->write.len != sizeof(uint16_t)) {
        return;
    }

    uint16_t descr_value = ((uint16_t)param->write.value[1] << 8) |
                           param->write.value[0];
    ESP_LOGI(GATTS_TABLE_TAG, "current descr_value: %u", descr_value);

    if (descr_value == 0x0001) {
        ESP_LOGI(GATTS_TABLE_TAG, "notify enable");
        portENTER_CRITICAL(&temp_task_lock);
        temp_notification_enabled = true;
        const bool isnt_create_task = (temp_task_handle == NULL);
        portEXIT_CRITICAL(&temp_task_lock);

        // 如果温度任务句柄是NULL则创建任务
        if (isnt_create_task) {
            /* 动态创建的任务自行删除后，由空闲任务回收其栈和任务控制块。 */
            TaskHandle_t new_task_handle = NULL;
            BaseType_t ret = xTaskCreate(temperature_task,
                                         "temperature_task",
                                         8192,
                                         NULL,
                                         10,
                                         &new_task_handle);
            portENTER_CRITICAL(&temp_task_lock);
            if (ret != pdPASS) {
                temp_notification_enabled = false;
            } else {
                temp_task_handle = new_task_handle;
            }
            portEXIT_CRITICAL(&temp_task_lock);
            if (ret != pdPASS) {
                ESP_LOGE(GATTS_TABLE_TAG, "create temperature task failed");
            }
        }
        portENTER_CRITICAL(&temp_task_lock);
        const bool enabled = temp_notification_enabled;
        portEXIT_CRITICAL(&temp_task_lock);
        ui_post(&(ui_event_t){
            .type = UI_EVENT_TEMP_NOTIFY,
            .value.temp_notify.enabled = enabled,
        });
    } else if (descr_value == 0x0000) {
        ESP_LOGI(GATTS_TABLE_TAG, "notify disable");
        portENTER_CRITICAL(&temp_task_lock);
        temp_notification_enabled = false;
        portEXIT_CRITICAL(&temp_task_lock);
        ui_post(&(ui_event_t){
            .type = UI_EVENT_TEMP_NOTIFY,
            .value.temp_notify.enabled = false,
        });
    } else {
        ESP_LOGW(GATTS_TABLE_TAG, "unsupported CCCD value: 0x%04x", descr_value);
    }
}

/**
 * @brief Decode a short FF03 write and queue the requested control action.
 * @param param GATT write event containing the command bytes.
 * @retval ESP_GATT_OK if queued; an ATT error status otherwise.
 */
static esp_gatt_status_t handle_command_write(const esp_ble_gatts_cb_param_t *param)
{
    if (param->write.len == 0 ||
        param->write.len > GATTS_COMMAND_CHAR_VAL_LEN_MAX) {
        return ESP_GATT_INVALID_ATTR_LEN;
    }
    if (!ble_command_dispatch(param->write.value, param->write.len)) {
        ESP_LOGW(GATTS_TABLE_TAG, "unsupported or unqueued control command");
        return ESP_GATT_ERROR;
    }
    telemetry_log_send(TELEMETRY_LOG_INFO, GATTS_TABLE_TAG,
                       "BLE menu command received", TELEMETRY_LOG_QUEUED);
    return ESP_GATT_OK;
}

/**
 * @brief 分发普通写入和长写入事件，并在需要时发送响应。
 * @param gatts_if [in] 当前 GATTS 接口。
 * @param param [in] 写入事件参数。
 * @retval 无。
 */
static void gatts_write_event_handler(esp_gatt_if_t gatts_if,
                                      esp_ble_gatts_cb_param_t *param)
{
    const uint16_t handle = param->write.handle;
    if (param->write.is_prep) {
        if (handle == heart_rate_handle_table[IDX_CHAR_VAL_COMMAND]) {
            if (param->write.need_rsp) {
                esp_ble_gatts_send_response(gatts_if, param->write.conn_id,
                                            param->write.trans_id, ESP_GATT_NOT_LONG, NULL);
            }
            return;
        }
        example_prepare_write_event_env(gatts_if, &prepare_write_env, param);
        return;
    }

    ESP_LOGI(GATTS_TABLE_TAG,
             "GATT_WRITE_EVT, handle = %d, value len = %d, value:",
             param->write.handle,
             param->write.len);
    ESP_LOG_BUFFER_HEX(GATTS_TABLE_TAG, param->write.value, param->write.len);

    if (handle == heart_rate_handle_table[IDX_CHAR_VAL_LED]) {
        handle_led_write(param);                 /* 写 FF01 的特征值 */
    } else if (handle == heart_rate_handle_table[IDX_CHAR_CFG_TEMP]) {
        handle_temperature_cccd_write(param);  /* 写 FF02 的通知配置描述符 */
    } else if (handle == heart_rate_handle_table[IDX_CHAR_VAL_COMMAND]) {
        const esp_gatt_status_t status = handle_command_write(param);
        if (param->write.need_rsp) {
            esp_err_t err = esp_ble_gatts_send_response(gatts_if, param->write.conn_id,
                                                        param->write.trans_id, status, NULL);
            if (err != ESP_OK) {
                ESP_LOGE(GATTS_TABLE_TAG, "command response failed: %s", esp_err_to_name(err));
            }
        }
    } else {
        ESP_LOGW(GATTS_TABLE_TAG, "unhandled write handle: 0x%04x", handle);
    }
    ui_post(&(ui_event_t){
        .type = UI_EVENT_BLE_WRITE,
        .value.ble_write = {
            .handle = param->write.handle,
            .data = param->write.value,
            .len = param->write.len,
        },
    });

    /* FF01 and the FF02 CCCD use ESP_GATT_AUTO_RSP; the stack acknowledges them. */
}

/**
 * @brief 处理当前配置文件的 GATTS 事件
 * @param event GATTS 事件类型
 * @param gatts_if 触发事件的 GATTS 接口
 * @param param 事件参数，不同事件对应不同的联合体成员
 * @retval 无
 * @note 负责创建属性表、启动服务、处理读写和连接事件。
 */
static void gatts_profile_event_handler(esp_gatts_cb_event_t event, esp_gatt_if_t gatts_if, esp_ble_gatts_cb_param_t *param)
{
    switch (event) {
        case ESP_GATTS_REG_EVT:{ // 当有GATT应用注册时
            /* 1.设置设备名 */
            esp_err_t set_dev_name_ret = esp_ble_gap_set_device_name(SAMPLE_DEVICE_NAME);
            if (set_dev_name_ret){
                ESP_LOGE(GATTS_TABLE_TAG, "set device name failed, error code = %x", set_dev_name_ret);
            }
            /* 2.配置广播数据 */
            esp_err_t ret = esp_ble_gap_config_adv_data(&adv_data);
            if (ret){
                ESP_LOGE(GATTS_TABLE_TAG, "config adv data failed, error code = %x", ret);
            }

            adv_config_done |= ADV_CONFIG_FLAG;
            /* 3.配置扫描应答数据 */
            ret = esp_ble_gap_config_adv_data(&scan_rsp_data);
            if (ret){
                ESP_LOGE(GATTS_TABLE_TAG, "config scan response data failed, error code = %x", ret);
            }

            adv_config_done |= SCAN_RSP_CONFIG_FLAG;
            /* 4.创建服务属性表，为六条属性分配handle */
            esp_err_t create_attr_ret = esp_ble_gatts_create_attr_tab(gatt_db, gatts_if, HRS_IDX_NB, SVC_INST_ID);
            // 这个函数会触发ESP_GATTS_CREAT_ATTR_TAB_EVT（异步）
            if (create_attr_ret){
                ESP_LOGE(GATTS_TABLE_TAG, "create attr table failed, error code = %x", create_attr_ret);
            }
        }
       	    break;
        case ESP_GATTS_READ_EVT:
            ESP_LOGI(GATTS_TABLE_TAG, "ESP_GATTS_READ_EVT");
       	    break;
        case ESP_GATTS_WRITE_EVT:
            gatts_write_event_handler(gatts_if, param);
       	    break;

            /* 只有Client发送Execute Write请求时才触发，将暂存在prepare_write_env中的分片数据写入，写入完成后释放prepare_write_env */
        case ESP_GATTS_EXEC_WRITE_EVT: 
            /* GATTC 准备写入数据的长度必须小于 GATTS_DEMO_CHAR_VAL_LEN_MAX 。 */
            ESP_LOGI(GATTS_TABLE_TAG, "ESP_GATTS_EXEC_WRITE_EVT");
            example_exec_write_event_env(&prepare_write_env, param);
            break;
        case ESP_GATTS_MTU_EVT:
            ESP_LOGI(GATTS_TABLE_TAG, "ESP_GATTS_MTU_EVT, MTU %d", param->mtu.mtu);
            break;
        case ESP_GATTS_CONF_EVT:
            ESP_LOGI(GATTS_TABLE_TAG, "ESP_GATTS_CONF_EVT, status = %d, attr_handle %d", param->conf.status, param->conf.handle);
            break;
        case ESP_GATTS_START_EVT:
            ESP_LOGI(GATTS_TABLE_TAG, "SERVICE_START_EVT, status %d, service_handle %d", param->start.status, param->start.service_handle);
            break;
        case ESP_GATTS_CONNECT_EVT:
            ESP_LOGI(GATTS_TABLE_TAG, "ESP_GATTS_CONNECT_EVT, conn_id = %d", param->connect.conn_id);
            ui_event_t connect_event_t = {
                .type = UI_EVENT_BLE_CONNECT,
                .value.ble_connect.connected = true,
            };
            memcpy(connect_event_t.value.ble_connect.remote_bda, param->connect.remote_bda, sizeof(param->connect.remote_bda));
            ui_post(&connect_event_t);
            ESP_LOG_BUFFER_HEX(GATTS_TABLE_TAG, param->connect.remote_bda, 6);
            heart_rate_profile_tab[PROFILE_APP_IDX].conn_id = param->connect.conn_id;
            esp_ble_conn_update_params_t conn_params = {0};
            memcpy(conn_params.bda, param->connect.remote_bda, sizeof(esp_bd_addr_t));
            /* 对于 iOS 系统，请参考苹果官方文档中关于蓝牙低功耗（BLE）连接参数的限制规定 */
            conn_params.latency = 0;
            conn_params.max_int = 0x20;                     /* 最大响应时间 = 0x20 乘以 1.25 毫秒 = 40 毫秒 */ 
            conn_params.min_int = 0x10;                     /* 最小响应时间 = 0x10 乘以 1.25 毫秒 = 20 毫秒 */ 
            conn_params.timeout = 400;                      /* 超时时间 = 400 乘以 10 毫秒 = 4000 毫秒 */  
            esp_ble_gap_update_conn_params(&conn_params);   /* 开始向对端设备发送更新连接参数。 */
            break;
        case ESP_GATTS_DISCONNECT_EVT:
            ESP_LOGI(GATTS_TABLE_TAG, "ESP_GATTS_DISCONNECT_EVT, reason = 0x%x", param->disconnect.reason);
            portENTER_CRITICAL(&temp_task_lock);
            temp_notification_enabled = false; // 断开连接了要把温度发送标记为false
            portEXIT_CRITICAL(&temp_task_lock);
            ui_post(&(ui_event_t){
                .type = UI_EVENT_TEMP_NOTIFY,
                .value.temp_notify.enabled = false,
            });
            ui_post(&(ui_event_t){
                .type = UI_EVENT_BLE_CONNECT,
                .value.ble_connect.connected = false,
            });
            /* 重新开始广播 */
            esp_ble_gap_start_advertising(&adv_params);
            break;
        case ESP_GATTS_CREAT_ATTR_TAB_EVT:{
            if (param->add_attr_tab.status != ESP_GATT_OK){
                ESP_LOGE(GATTS_TABLE_TAG, "create attribute table failed, error code=0x%x", param->add_attr_tab.status);
            }
            else if (param->add_attr_tab.num_handle != HRS_IDX_NB){
                ESP_LOGE(GATTS_TABLE_TAG, "create attribute table abnormally, num_handle (%d) \
                        doesn't equal to HRS_IDX_NB(%d)", param->add_attr_tab.num_handle, HRS_IDX_NB);
            }
            else {
                ESP_LOGI(GATTS_TABLE_TAG, "create attribute table successfully, the number handle = %d",param->add_attr_tab.num_handle);
                // 保存协议栈分配的全部handle
                memcpy(heart_rate_handle_table, param->add_attr_tab.handles, sizeof(heart_rate_handle_table));
                /* 启动服务 */
                esp_ble_gatts_start_service(heart_rate_handle_table[IDX_SVC]);
                // 产生ESP_GATTS_START_EVT（异步）
            }
            break;
        }
        default:
            break;
    }
}

/**
 * @brief GATTS 总事件回调，按接口将事件分发给配置文件
 * @param event GATTS 事件类型
 * @param gatts_if 触发事件的 GATTS 接口
 * @param param 事件参数，不同事件对应不同的联合体成员
 * @retval 无
 * @note 注册成功时保存 gatts_if；注册失败时记录错误并停止分发。
 *       ESP_GATT_IF_NONE 表示事件应分发给所有配置文件。
 */
static void gatts_event_handler(esp_gatts_cb_event_t event, esp_gatt_if_t gatts_if, esp_ble_gatts_cb_param_t *param)
{
    /* 如果事件是注册事件，则为每个配置文件存储 gatts_if */
    if (event == ESP_GATTS_REG_EVT) {
        if (param->reg.status == ESP_GATT_OK) {
            heart_rate_profile_tab[PROFILE_APP_IDX].gatts_if = gatts_if;
        } else {
            ESP_LOGE(GATTS_TABLE_TAG, "reg app failed, app_id %04x, status %d",
                    param->reg.app_id,
                    param->reg.status);
            return;
        }
    }
    do {
        int idx;
        for (idx = 0; idx < PROFILE_NUM; idx++) {
            /* ESP_GATT_IF_NONE，未指定特定的 gatt_if，需要调用每个配置文件的回调函数（配置文件数量PROFILE_NUM） */
            if (gatts_if == ESP_GATT_IF_NONE || gatts_if == heart_rate_profile_tab[idx].gatts_if) {
                if (heart_rate_profile_tab[idx].gatts_cb) {     
                    /* 将event继续传入具体处理事件的回调函数，让他来继续处理 */
                    heart_rate_profile_tab[idx].gatts_cb(event, gatts_if, param);
                }
            }
        }
    } while (0);
}
/**
 * @brief 注册GATTS、GAP回调函数，GATTS应用
 * @retval ESP_OK on success; an ESP_ERR_* code on failure.
 */
esp_err_t ble_gatt_server_register(void)
{
    esp_err_t ret;
    /* 注册GATTS事件回调函数 */
    ret = esp_ble_gatts_register_callback(gatts_event_handler);
    if (ret != ESP_OK) {
        return ret;
    }
    /* 注册GAP事件回调函数 */
    ret = esp_ble_gap_register_callback(gap_event_handler);
    if (ret != ESP_OK) {
        return ret;
    }
    /* 注册GATTS应用 */
    ret = esp_ble_gatts_app_register(ESP_APP_ID);
    if (ret != ESP_OK) {
        return ret;
    }

    return esp_ble_gatt_set_local_mtu(500);
}
