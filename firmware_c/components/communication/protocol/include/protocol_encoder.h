#pragma once

#include "device_status.h"
#include <stddef.h>
#include <stdint.h>

/**
 * @brief 将设备状态编码为遥测数据帧。
 * @param status [in] 要发送的设备状态。
 * @param packet_length [out] 编码后的帧长度。
 * @retval 成功时返回需由调用者 free() 的帧缓冲区；失败时返回 NULL。
 */
uint8_t *protocol_encode(const DeviceStatus *status, size_t *packet_length);

/**
 * @brief Encode a manually supplied log as a length-prefixed UTF-8 JSON frame.
 * @param level [in] Log level text such as INFO, WARN, or ERROR.
 * @param tag [in] Module name, at most 32 bytes.
 * @param message [in] UTF-8 message, at most 160 bytes.
 * @param packet_length [out] Frame length, set to zero on failure.
 * @retval Allocated frame on success; NULL on invalid input or allocation failure.
 * @note The caller owns the returned buffer and must free it.
 */
uint8_t *protocol_encode_log(const char *level, const char *tag,
                             const char *message, size_t *packet_length);
