#include "ble_ser.h"
#include "esp_bt.h"
#include "esp_bt_main.h"
#include "esp_log.h"

#include "ble_gatt.h"

static const char *TAG = "BLE_SERVER";


/**
 * @brief Ble server init.
 * @retval ESP_OK on success; an ESP_ERR_* code on failure.
 */
esp_err_t ble_server_init(void)
{
    esp_err_t ret;
    /* 释放蓝牙控制器内存 */
    ret = esp_bt_controller_mem_release(ESP_BT_MODE_CLASSIC_BT);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "failed to release Classic BT memory: %s", esp_err_to_name(ret));
        return ret;
    }
    /* 生成控制器默认配置 */
    esp_bt_controller_config_t bt_cfg = BT_CONTROLLER_INIT_CONFIG_DEFAULT();
    /* 用默认配置初始化控制器 */
    ret = esp_bt_controller_init(&bt_cfg);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "BLE controller initialization failed: %s", esp_err_to_name(ret));
        return ret;
    }
    /* 使能控制器 */
    ret = esp_bt_controller_enable(ESP_BT_MODE_BLE);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "BLE controller enable failed: %s", esp_err_to_name(ret));
        return ret;
    }
    /* 初始化bluedroid */
    ret = esp_bluedroid_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Bluedroid initialization failed: %s", esp_err_to_name(ret));
        return ret;
    }
    /* 使能bluedroid */
    ret = esp_bluedroid_enable();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Bluedroid enable failed: %s", esp_err_to_name(ret));
        return ret;
    }
    /* 注册GATTS、GAP回调函数，GATTS应用 */
    ret = ble_gatt_server_register();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "GATT server registration failed: %s", esp_err_to_name(ret));
        return ret;
    }

    ESP_LOGI(TAG, "BLE server initialized");
    return ESP_OK;
}
