#include "telemetry_service.h"

#include "app_config.h"
#include "device_status.h"
#include "led.h"
#include "protocol_decoder.h"
#include "protocol_encoder.h"
#include "system_monitor.h"
#include "uart_service.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include <stdlib.h>
#include <sys/time.h>

static const char tag[] = "Telemetry";
typedef struct {
    uint8_t *data;
    size_t length;
} tx_frame_t;

static QueueHandle_t tx_queue;
static TaskHandle_t monitor_task_handle;
static const char *const names[] = {"INFO", "WARN", "ERROR"};

/** 
 * @brief 把拥有所有权的完整帧放入发送队列。成功时由uart_task释放data，失败时由调用者释放。 
 * @note 数据帧是队列发送，日志帧在TELEMETRY_LOG_QUEUED模式下也是队列发送，都经过这个函数
 * */
static bool enqueue_frame(uint8_t *data, size_t length)
{
    if (tx_queue == NULL || data == NULL || length == 0U) return false;
    const tx_frame_t frame = {.data = data, .length = length};
    return xQueueSend(tx_queue, &frame, 0) == pdPASS;
}

bool telemetry_log_send(telemetry_log_level_t level, const char *tag,
                        const char *message, telemetry_log_mode_t mode)
{
    if (level < TELEMETRY_LOG_INFO || level > TELEMETRY_LOG_ERROR ||
        mode < TELEMETRY_LOG_QUEUED || mode > TELEMETRY_LOG_DIRECT) {
        return false;
    }
    size_t length = 0;
    uint8_t *packet = protocol_encode_log(names[level], tag, message, &length);
    if (packet == NULL) 
        return false;
    if (mode == TELEMETRY_LOG_QUEUED) {
        if (enqueue_frame(packet, length)) 
            return true; // 入队成功，packet因为是指针，释放责任由enqueue_frame交给uart_task
        // 入队失败free
        free(packet);
        return false;
    }
    else if (mode == TELEMETRY_LOG_DIRECT){
        const bool sent = uart_service_send(packet, length);
        free(packet);
        return sent;  
    }
    else{
        ESP_LOGE(tag,"Unknown sending mode.");
        free(packet);
        return false;
    }
}

/**
 * @brief 采集设备状态并尝试投递到遥测队列。
 * @retval 无。
 */
static void collect_status_n_post(void)
{
    const DeviceStatus status = system_monitor_collect();
    size_t length = 0;
    uint8_t *packet = protocol_encode(&status, &length);
    if (packet == NULL) return;
    if (!enqueue_frame(packet, length)) {
        free(packet);
        ESP_LOGW(tag, "Telemetry queue full; dropping snapshot");
    }
}

/**
 * @brief 定时或收到通知后采集设备状态。
 * @param arg [in] FreeRTOS 任务参数，未使用。
 * @retval 无。
 */
static void monitor_task(void *arg)
{
    (void)arg;
    while (true) {
        collect_status_n_post();
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(MONITOR_REPORT_INTERVAL_MS));
    }
}

/**
 * @brief 从遥测队列取出状态，编码并通过 UART 发送。
 * @param arg [in] FreeRTOS 任务参数，未使用。
 * @retval 无。
 * @note uart_task是tx_queue的唯一消费者
 */
static void uart_task(void *arg)
{
    (void)arg;
    tx_frame_t frame;
    while (true) {
        if (xQueueReceive(tx_queue, &frame, portMAX_DELAY) == pdPASS) {
            if (!uart_service_send(frame.data, frame.length)) {
                ESP_LOGW(tag, "UART write incomplete");
            }
            free(frame.data);
        }
    }
}

/**
 * @brief 接收 UART 命令帧，处理状态查询和时间同步。
 * @param arg [in] FreeRTOS 任务参数，未使用。
 * @retval 无。
 */
static void command_task(void *arg)
{
    (void)arg;
    FrameStructure frame = {0};
    while (true) {
        uint8_t byte = 0;  
        // uart_service_receive是阻塞的
        if (uart_service_receive(&byte, 1, 1000) != 1) {
            continue;
        }
        /* --- 读数据帧header 1Byte by 1Byte --- */
        if (frame.headerBytes < MONITOR_HEADER_SIZE) {
            frame.header[frame.headerBytes++] = byte;
            if (frame.headerBytes < MONITOR_HEADER_SIZE) {
                continue;
            }
            frame.payloadSize = ((size_t)frame.header[0] << 8U) | frame.header[1];
            if (frame.payloadSize == 0 || frame.payloadSize > MONITOR_MAX_COMMAND_SIZE) {
                frame.headerBytes = 0;
                frame.payloadBytes = 0;
                frame.payloadSize = 0;
            }
            continue;
        }
        /* --- 读数据帧 payload 1Byte by 1Byte --- */
        frame.payload[frame.payloadBytes++] = byte;
        if (frame.payloadBytes < frame.payloadSize) {
            continue;
        }

        switch (protocol_decode(&frame)) {
        case COMMAND_GET_STATUS:
            if (monitor_task_handle != NULL) {
                xTaskNotifyGive(monitor_task_handle);
            }
            break;
        /* 
        关于时间获取：
        OLED 显示的日期时间来自 ESP32 的系统时钟。系统时钟由 Qt 上位机通过 UART0 校准；
        OLED 自己不从串口取时间，也不使用运行时长推算日期
        */
        case COMMAND_SET_TIME: {
            time_t epoch;
            if (protocol_decode_time(&frame, &epoch)) {
                const struct timeval tv = {.tv_sec = epoch, .tv_usec = 0};
                // 设置 ESP32 的系统时钟（这个时钟是整个系统的共享资源）；这是校时生效的关键调用。
                if (settimeofday(&tv, NULL) == 0) {
                    ESP_LOGI(tag, "System time synchronized from UART");
                    telemetry_log_send(TELEMETRY_LOG_INFO, tag,
                                       "System time synchronized from UART",
                                       TELEMETRY_LOG_DIRECT);
                } else {
                    ESP_LOGW(tag, "Unable to set system time");
                }
            } else {
                ESP_LOGW(tag, "Invalid set_time command");
            }
            break;
        }
        case COMMAND_OTHER:
            ESP_LOGI(tag, "Other command received.");
            break;
        default:
            ESP_LOGW(tag, "Ignoring unsupported UART command");
            break;
        }
        frame.headerBytes = 0;
        frame.payloadBytes = 0;
        frame.payloadSize = 0;
    }
}

/**
 * @brief Telemetry service init.
 * @retval no return value.
 */
void telemetry_service_init(void)
{
    tx_queue = xQueueCreate(8, sizeof(tx_frame_t));
    if (tx_queue == NULL) {
        ESP_LOGE(tag, "Unable to create telemetry queue");
        abort();
    }
    xTaskCreatePinnedToCore(monitor_task, "monitor_task", 4096, NULL, 4,
                            &monitor_task_handle, 0);
    xTaskCreatePinnedToCore(uart_task, "uart_task", 4096, NULL, 5, NULL, 1);
    xTaskCreatePinnedToCore(command_task, "command_task", 4096, NULL, 5, NULL, 1);
}
