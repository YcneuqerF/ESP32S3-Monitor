#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/**
 * @brief 配置遥测 UART 的参数、引脚并安装驱动。
 * @retval 无。
 */
void uart_service_init(void);

/**
 * @brief 通过遥测 UART 发送数据。
 * @param data [in] 待发送的数据。
 * @param length [in] 数据长度，单位为字节。
 * @retval true 全部写入；false 参数无效或写入不完整。
 */
bool uart_service_send(const uint8_t *data, size_t length);

/**
 * @brief 从遥测 UART 读取数据。
 * @param data [out] 接收缓冲区。
 * @param length [in] 缓冲区长度，单位为字节。
 * @param timeout_ms [in] 等待超时时间，单位为毫秒。
 * @retval 实际读取的字节数；参数无效时返回 0。
 */
int uart_service_receive(uint8_t *data, size_t length, uint32_t timeout_ms);
