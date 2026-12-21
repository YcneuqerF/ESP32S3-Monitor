#include "iic.h"

i2c_obj_t iic_master[I2C_NUM_MAX];

/**
 * @brief Initialize the ESP-IDF I2C master bus.
 * @param iic_port I2C controller number.
 * @retval initialized I2C bus object; invalid port or driver errors trigger ESP_ERROR_CHECK.
 */
i2c_obj_t iic_init(uint8_t iic_port)
{
    /* 新驱动：总线只创建一次，通信速率在添加设备时设置。 */
    ESP_ERROR_CHECK(iic_port < I2C_NUM_MAX ? ESP_OK : ESP_ERR_INVALID_ARG);
    i2c_obj_t *self = &iic_master[iic_port];
    if (self->bus_handle != NULL && self->init_flag == ESP_OK)
    {
        return *self;
    }

    self->port = (i2c_port_num_t)iic_port;
    self->scl = iic_port == I2C_NUM_0 ? IIC0_SCL_GPIO_PIN : IIC1_SCL_GPIO_PIN;
    self->sda = iic_port == I2C_NUM_0 ? IIC0_SDA_GPIO_PIN : IIC1_SDA_GPIO_PIN;

    i2c_master_bus_config_t bus_config = {0};
    bus_config.i2c_port = self->port;
    bus_config.sda_io_num = self->sda;
    bus_config.scl_io_num = self->scl;
    bus_config.clk_source = I2C_CLK_SRC_DEFAULT;
    bus_config.glitch_ignore_cnt = 7;
    bus_config.flags.enable_internal_pullup = true;

    self->init_flag = i2c_new_master_bus(&bus_config, &self->bus_handle);
    ESP_ERROR_CHECK(self->init_flag);
    return *self;
}
