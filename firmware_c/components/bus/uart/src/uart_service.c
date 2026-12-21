#include "uart_service.h"

#include "driver/uart.h"
#include "esp_check.h"
#include "app_config.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#define UART_MONITOR_PORT_AFTER_CAST ((uart_port_t)MONITOR_UART_PORT)

static SemaphoreHandle_t uart_tx_mutex;

/**
 * @brief Configure the telemetry UART pins and driver.
 * @retval no return value.
 */
void uart_service_init(void)
{
    uart_config_t config = {0};
    config.baud_rate = MONITOR_UART_BAUD_RATE;  /* 波特率 */
    config.data_bits = UART_DATA_8_BITS;        /* 每字节中的位数 */
    config.parity = UART_PARITY_DISABLE;        /* 是否开启奇偶校验 */
    config.stop_bits = UART_STOP_BITS_1;        /* 停止位的数量 */
    config.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;/* 禁用流控制 */
    config.rx_flow_ctrl_thresh = 0;             /* 硬件控制流阈值 */
    config.source_clk = UART_SCLK_DEFAULT;      /* 时钟源 */

    /* 1.配置UART端口 */
    ESP_ERROR_CHECK(uart_param_config(UART_MONITOR_PORT_AFTER_CAST, &config));
    /* 2.配置UART引脚 */
    ESP_ERROR_CHECK(uart_set_pin(UART_MONITOR_PORT_AFTER_CAST,
                                 MONITOR_UART_TX_GPIO, MONITOR_UART_RX_GPIO,
                                 UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
    /* 3.安装驱动 */
    ESP_ERROR_CHECK(uart_driver_install(UART_MONITOR_PORT_AFTER_CAST,   /* UART port number */
                                        2048,                           /* UART RX ring buffer size */
                                        0,                              /* UART TX ring buffer size */
                                        0,                              /* UART event queue size/depth */
                                        NULL,                           /* UART event queue handle */
                                        0));                            /* Flags used to allocate the interrupt */
                                        // 这里tx_buffer_size为什么为0？
    
    uart_tx_mutex = xSemaphoreCreateMutex();
    ESP_ERROR_CHECK(uart_tx_mutex != NULL ? ESP_OK : ESP_ERR_NO_MEM);
}

/**
 * @brief Write a complete telemetry buffer to the configured UART.
 * @param data source bytes to transmit.
 * @param length data length in bytes.
 * @retval true on success; false on failure.
 */
bool uart_service_send(const uint8_t *data, size_t length)
{
    if (data == NULL || length == 0 || uart_tx_mutex == NULL) {
        return false;
    }
    /* 锁覆盖整个帧：排队发送和直接发送都经过这里。仅可从任务调用。
    先取得锁的任务写完该帧并释放锁，另一任务才能进入写入区域
    （另一个任务会阻塞等待知道获得锁） */
    xSemaphoreTake(uart_tx_mutex, portMAX_DELAY);
    const int written = uart_write_bytes(UART_MONITOR_PORT_AFTER_CAST,
                                         data, length);
    // 发完了释放锁
    xSemaphoreGive(uart_tx_mutex);
    return written == (int)length;
}

/**
 * @brief Read up to length bytes from the configured UART.
 * @param data destination for received bytes.
 * @param length data length in bytes.
 * @param timeoutMs receive timeout in milliseconds.
 * @retval number of bytes read, zero on timeout or invalid input, or a driver error code.
 */
int uart_service_receive(uint8_t *data, size_t length, uint32_t timeoutMs)
{
    if (data == NULL || length == 0) {
        return 0;
    }
    return uart_read_bytes(UART_MONITOR_PORT_AFTER_CAST, data, length,
                           pdMS_TO_TICKS(timeoutMs));
}
