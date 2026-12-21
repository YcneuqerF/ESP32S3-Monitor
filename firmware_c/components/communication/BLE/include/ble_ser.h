#pragma once

#include "esp_err.h"

/**
 * @brief Initialize the BLE controller, Bluedroid and GATT server.
 *
 * @return ESP_OK on success, otherwise an ESP-IDF error code.
 */
esp_err_t ble_server_init(void);

