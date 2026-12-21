#include "protocol_decoder.h"

#include "app_config.h"
#include <limits.h>
#include <string.h>

/**
 * @brief Identify a command in a decoded frame.
 * @param frame received protocol frame.
 * @retval recognized command kind, or COMMAND_OTHER for an unknown frame.
 */
CommandType protocol_decode(const FrameStructure *frame)
{
    static const char command[] = MONITOR_GET_STATUS_COMMAND;
    if (frame != NULL && frame->payloadSize == sizeof(command) - 1 &&
        memcmp(frame->payload, command, sizeof(command) - 1) == 0) {
        return COMMAND_GET_STATUS;
    }
    static const char set_time_prefix[] = MONITOR_SET_TIME_PREFIX;
    if (frame != NULL && frame->payloadSize > sizeof(set_time_prefix) &&
        memcmp(frame->payload, set_time_prefix, sizeof(set_time_prefix) - 1) == 0) {
        return COMMAND_SET_TIME;
    }
    return COMMAND_OTHER;
}

/**
 * @brief Read the Unix timestamp from a set-time command.
 * @param frame received protocol frame.
 * @param epoch output Unix timestamp in seconds.
 * @retval true if a valid timestamp was decoded; false otherwise.
 */
bool protocol_decode_time(const FrameStructure *frame, time_t *epoch)
{
    static const char prefix[] = MONITOR_SET_TIME_PREFIX;
    const size_t prefix_size = sizeof(prefix) - 1;
    // 检查固定前缀、结尾 }、纯数字时间戳
    if (frame == NULL || epoch == NULL || frame->payloadSize <= prefix_size + 1 ||
        memcmp(frame->payload, prefix, prefix_size) != 0 ||
        frame->payload[frame->payloadSize - 1] != '}') {
        return false;
    }

    uint64_t seconds = 0;
    for (size_t index = prefix_size; index < frame->payloadSize - 1; ++index) {
        const uint8_t ch = frame->payload[index];
        if (ch < '0' || ch > '9') {
            return false;
        }
        const uint8_t digit = ch - '0';
        // 检查取值范围
        if (seconds > (INT64_MAX - digit) / 10U) {
            return false;
        }
        seconds = seconds * 10U + digit;
    }
    if (seconds < 1577836800ULL || (sizeof(time_t) == 4 && seconds > INT32_MAX)) {
        return false;
    }
    *epoch = (time_t)seconds;
    return true;
}
