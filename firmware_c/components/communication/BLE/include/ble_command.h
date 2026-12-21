#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/**
 * @brief Parse a BLE control command and forward its action to the owning task.
 * @param data Command bytes; a terminating NUL is not required.
 * @param length Number of command bytes.
 * @retval true if a supported command was queued; false otherwise.
 * @note Currently accepts the exact ASCII commands up, down, enter and back.
 */
bool ble_command_dispatch(const uint8_t *data, size_t length);
