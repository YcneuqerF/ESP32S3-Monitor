#pragma once

#include "protocol_frame.h"
#include <stdbool.h>
#include <time.h>

/**
 * @brief 识别接收帧中的命令类型。
 * @param frame [in] 待解析的协议帧。
 * @retval 识别出的命令类型；无法识别时返回 COMMAND_OTHER。
 */
CommandType protocol_decode(const FrameStructure *frame);

/**
 * @brief 从校时命令帧中解析 Unix 时间戳。
 * @param frame [in] 待解析的协议帧。
 * @param epoch [out] 解析出的时间戳。
 * @retval true 解析成功；false 帧或参数无效。
 */
bool protocol_decode_time(const FrameStructure *frame, time_t *epoch);
