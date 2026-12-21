#pragma once

#include "app_config.h"
#include <stddef.h>
#include <stdint.h>

/**
 * @brief 串口命令帧的接收状态及负载缓存。
 * @note 两字节帧头使用大端序表示负载长度。
 */
typedef struct {
    uint8_t payload[MONITOR_MAX_COMMAND_SIZE]; /**< 命令负载 */
    uint8_t header[MONITOR_HEADER_SIZE];       /**< 长度帧头 */
    size_t headerBytes;                        /**< 已接收帧头字节数 */
    size_t payloadBytes;                       /**< 已接收负载字节数 */
    size_t payloadSize;                        /**< 帧头声明的负载长度 */
} FrameStructure;

/**
 * @brief 已识别的串口命令类型。
 */
typedef enum {
    COMMAND_GET_STATUS, /**< 请求立即上报状态 */
    COMMAND_SET_TIME,   /**< 设置系统时间 */
    COMMAND_OTHER       /**< 未识别的命令 */
} CommandType;
