#pragma once

#include <string.h>
#include "esp_log.h"
#include "driver/spi_master.h"
#include "driver/gpio.h"

#define SPI_MOSI_GPIO_PIN GPIO_NUM_11
#define SPI_SCK_GPIO_PIN  GPIO_NUM_12
#define SPI_MISO_GPIO_PIN GPIO_NUM_13

/**
 * @brief       初始化SPI
 * @param       none
 * @retval      esp_err_t
 */
esp_err_t spi2_init(void);
/**
 * @brief       SPI发送命令
 * @param[in]       handle  SPI句柄
 * @param[in]      cmd     要发送命令
 * @retval      esp_err_t
 */
esp_err_t spi2_write_cmd(spi_device_handle_t handle, uint8_t cmd);
/**
 * @brief       SPI发送数据
 * @param       handle : SPI句柄
 * @param       data   : 要发送的数据
 * @param       len    : 要发送的数据长度 
 * @retval      esp_err_t
 */
esp_err_t spi2_write_data(spi_device_handle_t handle, 
                          const uint8_t *data, 
                          int len);

/**
 * @brief       SPI处理数据
 * @param       handle       : SPI句柄
 * @param       data         : 要发送的数据 
 * @retval      t.rx_data[0] : 接收到的数据
 */
uint8_t spi2_transfer_byte(spi_device_handle_t handle, uint8_t data);