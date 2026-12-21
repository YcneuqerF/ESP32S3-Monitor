#include "spi.h"

/**
 * @brief Initialize the SPI2 master bus and LCD device.
 * @retval ESP_OK on success; an ESP_ERR_* code on failure.
 */
esp_err_t spi2_init(void)
{
    spi_bus_config_t spi_bus_config = {
        .miso_io_num = SPI_MISO_GPIO_PIN,
        .mosi_io_num = SPI_MOSI_GPIO_PIN,
        .sclk_io_num = SPI_SCK_GPIO_PIN,
        .quadhd_io_num = -1, /* SPI写保护信号引脚，该引脚未使能，表示读写都使能 */
        .quadwp_io_num = -1, /* SPI保持信号引脚，该引脚未使能 */
        .max_transfer_sz = 320 * 240 * 2,  /* 数值对应2.4寸屏幕，一帧中RGB565数据的字节数，单位byte */
    };

    return spi_bus_initialize(SPI2_HOST, &spi_bus_config, SPI_DMA_CH_AUTO);
}

/**
 * @brief Send one command byte to the SPI device.
 * @param handle SPI device handle.
 * @param cmd command byte.
 * @retval ESP_OK on success; an ESP_ERR_* code on failure.
 */
esp_err_t spi2_write_cmd(spi_device_handle_t handle, uint8_t cmd)
{
    spi_transaction_t t = {0};

    t.length = 8;                                       /* 要传输的位数 一个字节 8位 */
    t.tx_buffer = &cmd;                                 /* 将命令填充进去 */
    return spi_device_polling_transmit(handle, &t);      /* 开始传输 */
}

/**
 * @brief Send a data buffer to the SPI device.
 * @param handle SPI device handle.
 * @param data bytes to transmit.
 * @param len buffer length in bytes.
 * @retval ESP_OK on success; an ESP_ERR_* code on failure.
 */
esp_err_t spi2_write_data(spi_device_handle_t handle, 
                          const uint8_t *data, 
                          int len)
{
    spi_transaction_t t = {0};

    if (len == 0)
    {
        return ESP_ERR_INVALID_SIZE;                                     /* 长度为0 没有数据要传输 */
    }

    t.length = len * 8;                             /* 要传输的位数 一个字节 8位 */
    t.tx_buffer = data;                             /* 将命令填充进去 */
    return spi_device_polling_transmit(handle, &t);  /* 开始传输 */
}

/**
 * @brief Transfer one byte over SPI and return the received byte.
 * @param handle SPI device handle.
 * @param data byte to transmit.
 * @retval byte received during the SPI transfer.
 */
uint8_t spi2_transfer_byte(spi_device_handle_t handle, uint8_t data)
{
    spi_transaction_t t;

    memset(&t, 0, sizeof(t));

    t.flags = SPI_TRANS_USE_TXDATA | SPI_TRANS_USE_RXDATA;
    t.length = 8;
    t.tx_data[0] = data;
    spi_device_transmit(handle, &t);

    return t.rx_data[0];
}