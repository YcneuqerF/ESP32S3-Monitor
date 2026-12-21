#include "protocol_encoder.h"

#include "app_config.h"
#include <limits.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/**
 * @brief 将复位原因编号转换为遥测中使用的名称。
 * @param reason [in] ESP 复位原因编号。
 * @retval 对应的静态字符串；未知编号返回 UNKNOWN_RESET。
 */
static const char *reset_reason_name(uint32_t reason)
{
    switch (reason) {
    case 1: return "POWERON_RESET";
    case 3: return "SW_RESET";
    case 4: return "PANIC_RESET";
    case 5: return "INT_WDT_RESET";
    case 6: return "TASK_WDT_RESET";
    case 7: return "WDT_RESET";
    case 8: return "DEEPSLEEP_RESET";
    case 9: return "BROWNOUT_RESET";
    case 14: return "POWER_GLITCH_RESET";
    case 15: return "CPU_LOCKUP_RESET";
    default: return "UNKNOWN_RESET";
    }
}

/** @brief Convert the ESP-IDF chip model to a readable protocol value. */
static const char *chip_model_name(esp_chip_model_t model)
{
    switch (model) {
    case CHIP_ESP32: return "ESP32";
    case CHIP_ESP32S2: return "ESP32-S2";
    case CHIP_ESP32S3: return "ESP32-S3";
    case CHIP_ESP32C3: return "ESP32-C3";
    case CHIP_ESP32C2: return "ESP32-C2";
    case CHIP_ESP32C6: return "ESP32-C6";
    case CHIP_ESP32H2: return "ESP32-H2";
    case CHIP_ESP32P4: return "ESP32-P4";
    case CHIP_ESP32C61: return "ESP32-C61";
    case CHIP_ESP32C5: return "ESP32-C5";
    case CHIP_ESP32H21: return "ESP32-H21";
    case CHIP_ESP32H4: return "ESP32-H4";
    default: return "UNKNOWN";
    }
}

/**
 * @brief Encode a device status snapshot as a length-prefixed JSON frame.
 * @param[in] status device status snapshot to fill or encode.
 * @param[out] packet_length output length of the encoded packet in bytes.
 * @retval allocated frame on success; NULL on error. Caller frees the frame.
 */
uint8_t *protocol_encode(const DeviceStatus *status, size_t *packet_length)
{
    /* 定义Json格式模板 */
    static const char format[] =
        "{\"type\":\"status\",\"device\":\"%s\",\"firmware\":\"%s\","
        "\"uptime\":%llu,\"cpu\":{\"core0\":%.1f,\"core1\":%.1f,\"freq\":%u,"
        "\"chip\":{\"model\":\"%s\",\"cores\":%u,\"revision\":%u,\"features\":%u}},"
        "\"memory\":{\"heapFree\":%u,\"heapMinimum\":%u,\"psramFree\":%u,"
        "\"flashSize\":%u,\"psramSize\":%zu},"
        "\"temperature\":%.1f,\"wifi\":{\"connected\":%s,\"rssi\":%d},"
        "\"resetReason\":\"%s\",\"watchdogCount\":%u}";

    if (packet_length == NULL) {
        return NULL;
    }
    *packet_length = 0;
    if (status == NULL) {
        return NULL;
    }

#define STATUS_ARGS \
    MONITOR_DEVICE_ID, MONITOR_FIRMWARE_VERSION, \
    (unsigned long long)status->uptimeMs, \
    (double)status->cpu.core0Load, (double)status->cpu.core1Load, \
    (unsigned)status->cpu.frequencyMHz, \
    chip_model_name(status->cpu.chip_info.model), \
    (unsigned)status->cpu.chip_info.cores, \
    (unsigned)status->cpu.chip_info.revision, \
    (unsigned)status->cpu.chip_info.features, \
    (unsigned)status->memory.freeHeap, \
    (unsigned)status->memory.minimumFreeHeap, \
    (unsigned)status->memory.freePsram, \
    (unsigned)status->memory.flash_size, status->memory.psram_size, \
    (double)status->temperature, \
    status->wifi.connected ? "true" : "false", status->wifi.rssi, \
    reset_reason_name(status->resetReason), \
    (unsigned)status->watchdogCount

    // 先计算JSON所需长度
    const int required = snprintf(NULL, 0, format, STATUS_ARGS); // snprintf NULL 不会写入缓冲区
    // 检查计算结果，UINT16_MAX是因为header最多2byte
    // 如果要改header，这里也要跟着改
    if (required <= 0 || required > UINT16_MAX) {
        return NULL;
    }

    const size_t payload_length = (size_t)required;
    // 3U 包含了 2字节header + 1字节字符串终止符
    uint8_t *packet = malloc(payload_length + 3U);
    if (packet == NULL) {
        return NULL;
    }
    /* 写入payload */
    // 第二次snprintf从packet+MONITOR_HEADER_SIZE开始写，缓冲区大小payload_length + 1U(\0)
    const int written = snprintf((char *)packet + MONITOR_HEADER_SIZE,
                                 payload_length + 1U, format, STATUS_ARGS);

/* #undef 取消 STATUS_ARGS 宏定义 避免影响文件后面的代码 */
#undef STATUS_ARGS 
    // 若实际写入的(written)与之前计算的(required)不一致，释放并返回NULL
    if (written != required) {
        free(packet);
        return NULL;
    }
    /* 写入header */
    // 目前header内容就是负载的长度
    packet[0] = (uint8_t)((payload_length >> 8U) & 0xffU); // 取高8位
    packet[1] = (uint8_t)(payload_length & 0xffU);         // 取低8位
    *packet_length = payload_length + MONITOR_HEADER_SIZE;
    return packet;
}

/** @brief Append JSON string content with control characters escaped. */
static bool append_json_string(char *dst, size_t capacity, size_t *used,
                               const char *src)
{
    static const char hex[] = "0123456789abcdef";
    while (*src != '\0') {
        const unsigned char ch = (unsigned char)*src++;
        const size_t count = ch < 0x20U ? 6U :
                             (ch == '"' || ch == '\\' ? 2U : 1U);
        if (*used + count >= capacity) {
            return false;
        }
        if (count == 6U) {
            dst[(*used)++] = '\\'; dst[(*used)++] = 'u';
            dst[(*used)++] = '0'; dst[(*used)++] = '0';
            dst[(*used)++] = hex[ch >> 4U]; dst[(*used)++] = hex[ch & 0x0fU];
        } else {
            if (count == 2U) dst[(*used)++] = '\\';
            dst[(*used)++] = (char)ch;
        }
    }
    dst[*used] = '\0';
    return true;
}

uint8_t *protocol_encode_log(const char *level, const char *tag,
                             const char *message, size_t *packet_length)
{
    if (packet_length == NULL) return NULL;
    *packet_length = 0;
    if (level == NULL || tag == NULL || message == NULL ||
        (strcmp(level, "INFO") != 0 && strcmp(level, "WARN") != 0 &&
         strcmp(level, "ERROR") != 0) ||
        strnlen(tag, 33U) > 32U || strnlen(message, 161U) > 160U) {
        return NULL;
    }

    char json[640];
    int prefix = snprintf(json, sizeof(json),
                          "{\"type\":\"log\",\"level\":\"%s\",\"tag\":\"",
                          level);
    if (prefix <= 0 || (size_t)prefix >= sizeof(json)) return NULL;
    size_t used = (size_t)prefix;
    if (!append_json_string(json, sizeof(json), &used, tag)) return NULL;
    prefix = snprintf(json + used, sizeof(json) - used, "\",\"message\":\"");
    if (prefix <= 0 || (size_t)prefix >= sizeof(json) - used) return NULL;
    used += (size_t)prefix;
    if (!append_json_string(json, sizeof(json), &used, message) ||
        used + 3U > sizeof(json) || used + 2U > UINT16_MAX) return NULL;
    json[used++] = '"';
    json[used++] = '}';

    const size_t length = used + MONITOR_HEADER_SIZE;
    uint8_t *packet = malloc(length);
    if (packet == NULL) return NULL;
    packet[0] = (uint8_t)(used >> 8U);
    packet[1] = (uint8_t)used;
    memcpy(packet + MONITOR_HEADER_SIZE, json, used);
    *packet_length = length;
    return packet;
}
