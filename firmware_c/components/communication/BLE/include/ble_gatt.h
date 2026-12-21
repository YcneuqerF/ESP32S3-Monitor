#pragma once

#include "esp_err.h"

/** @brief GATT 属性表索引。 */
enum
{
    IDX_SVC,
    IDX_CHAR_LED,
    IDX_CHAR_VAL_LED,
    IDX_CHAR_TEMP,
    IDX_CHAR_VAL_TEMP,
    IDX_CHAR_CFG_TEMP,
    IDX_CHAR_COMMAND,
    IDX_CHAR_VAL_COMMAND,
    HRS_IDX_NB,
};

/**
 * @brief 注册 BLE GATT 服务及事件回调。
 * @retval ESP_OK 注册成功；其他值表示初始化或注册失败。
 */
esp_err_t ble_gatt_server_register(void);

