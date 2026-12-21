#include "rmt_nec_rx.h"

#include <stddef.h>

#include "driver/rmt_rx.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

#define RMT_RESOLUTION_HZ 1000000U /* 1 tick = 1 us */
#define RMT_SYMBOL_COUNT 64U
#define NEC_FRAME_SYMBOLS 34U
#define NEC_REPEAT_SYMBOLS 2U
#define NEC_MARGIN_US 200U

static QueueHandle_t receive_queue;
static rmt_channel_handle_t rx_channel;
static rmt_symbol_word_t raw_symbols[RMT_SYMBOL_COUNT];
static rmt_nec_frame_t previous_frame;
static bool previous_frame_valid;

/**
 * @brief 只在 ISR 中投递接收结果；符号缓冲区由驱动持有。
 * @param channel [in] 完成接收的 RMT 通道，未使用。
 * @param edata [in] 本次接收的符号位置与数量。
 * @param user_data [in] 接收队列句柄。
 * @retval true 唤醒了更高优先级任务；false 未唤醒。
 */
static bool rmt_rx_done_callback(rmt_channel_handle_t channel,
                                 const rmt_rx_done_event_data_t *edata,
                                 void *user_data)
{
    (void)channel;
    BaseType_t higher_priority_woken = pdFALSE;
    xQueueSendFromISR((QueueHandle_t)user_data, edata, &higher_priority_woken);
    return higher_priority_woken == pdTRUE;
}

/**
 * @brief 判断一个脉冲时长是否落在 NEC 容差内。
 * @param actual [in] 接收时长，单位微秒。
 * @param expected [in] 标准时长，单位微秒。
 * @retval true 在容差内；false 不在容差内。
 */
static bool duration_matches(uint32_t actual, uint32_t expected)
{
    return actual >= expected - NEC_MARGIN_US &&
           actual <= expected + NEC_MARGIN_US;
}

/**
 * @brief 按 NEC 低位先行规则解码 16 位时序。
 * @param symbols [in] 至少 16 个数据符号。
 * @param value [out] 解码得到的 16 位数。
 * @retval true 时序有效；false 时序无效。
 */
static bool decode_word(const rmt_symbol_word_t *symbols, uint16_t *value)
{
    uint16_t decoded = 0;
    for (unsigned bit = 0; bit < 16U; ++bit) {
        const rmt_symbol_word_t *symbol = &symbols[bit];
        if (!duration_matches(symbol->duration0, 560U)) {
            return false;
        }
        if (duration_matches(symbol->duration1, 1690U)) {
            decoded |= (uint16_t)(1U << bit);
        } else if (!duration_matches(symbol->duration1, 560U)) {
            return false;
        }
    }
    *value = decoded;
    return true;
}

/**
 * @brief 校验帧头、32 位负载及 NEC 命令反码。
 * @param symbols [in] 至少 33 个符号，末尾停止符号不参与解码。
 * @param frame [out] 解码成功的地址和命令。
 * @retval true 帧有效；false 帧无效。
 */
static bool decode_frame(const rmt_symbol_word_t *symbols, rmt_nec_frame_t *frame)
{
    if (!duration_matches(symbols[0].duration0, 9000U) ||
        !duration_matches(symbols[0].duration1, 4500U) ||
        !decode_word(&symbols[1], &frame->address) ||
        !decode_word(&symbols[17], &frame->command)) {
        return false;
    }
    const uint8_t command = (uint8_t)frame->command;
    const uint8_t inverted = (uint8_t)(frame->command >> 8U);
    if ((uint8_t)(command ^ inverted) != 0xffU) {
        return false;
    }
    frame->repeat = false;
    return true;
}

esp_err_t rmt_nec_rx_init(void)
{
    if (rx_channel != NULL || receive_queue != NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    esp_err_t err = gpio_reset_pin(RMT_IN_GPIO_PIN);
    if (err != ESP_OK) {
        return err;
    }
    receive_queue = xQueueCreate(1, sizeof(rmt_rx_done_event_data_t));
    if (receive_queue == NULL) {
        return ESP_ERR_NO_MEM;
    }

    const rmt_rx_channel_config_t channel_config = {
        .gpio_num = RMT_IN_GPIO_PIN,
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = RMT_RESOLUTION_HZ,
        .mem_block_symbols = RMT_SYMBOL_COUNT,
    };
    err = rmt_new_rx_channel(&channel_config, &rx_channel);
    if (err != ESP_OK) {
        goto fail;
    }
    const rmt_rx_event_callbacks_t callbacks = {
        .on_recv_done = rmt_rx_done_callback,
    };
    err = rmt_rx_register_event_callbacks(rx_channel, &callbacks, receive_queue);
    if (err != ESP_OK) {
        goto fail;
    }
    err = rmt_enable(rx_channel);
    if (err == ESP_OK) {
        previous_frame_valid = false;
        return ESP_OK;
    }

fail:
    if (rx_channel != NULL) {
        rmt_del_channel(rx_channel);
        rx_channel = NULL;
    }
    vQueueDelete(receive_queue);
    receive_queue = NULL;
    return err;
}

esp_err_t rmt_nec_rx_read(rmt_nec_frame_t *frame)
{
    if (frame == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (rx_channel == NULL || receive_queue == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    const rmt_receive_config_t receive_config = {
        .signal_range_min_ns = 1250U,
        .signal_range_max_ns = 12000000U,
    };
    esp_err_t err = rmt_receive(rx_channel, raw_symbols, sizeof(raw_symbols),
                                &receive_config);
    if (err != ESP_OK) {
        return err;
    }

    rmt_rx_done_event_data_t received;
    xQueueReceive(receive_queue, &received, portMAX_DELAY);
    if (received.received_symbols == NULL) {
        return ESP_ERR_INVALID_RESPONSE;
    }
    if (received.num_symbols == NEC_FRAME_SYMBOLS) {
        rmt_nec_frame_t decoded = {0};
        if (!decode_frame(received.received_symbols, &decoded)) {
            return ESP_ERR_INVALID_RESPONSE;
        }
        previous_frame = decoded;
        previous_frame_valid = true;
        *frame = decoded;
        return ESP_OK;
    }
    if (received.num_symbols == NEC_REPEAT_SYMBOLS &&
        duration_matches(received.received_symbols[0].duration0, 9000U) &&
        duration_matches(received.received_symbols[0].duration1, 2250U)) {
        if (!previous_frame_valid) {
            return ESP_ERR_NOT_FOUND;
        }
        *frame = previous_frame;
        frame->repeat = true;
        return ESP_OK;
    }
    return ESP_ERR_INVALID_RESPONSE;
}
