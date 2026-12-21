#pragma once

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_err.h"

/**
 * @brief I²C 主总线及其 GPIO 配置。
 */
typedef struct _i2c_obj_t {
    // i2c_port_t port;
    i2c_port_num_t port;           /**< I²C 控制器编号 */
    gpio_num_t scl;                /**< 时钟引脚 */
    gpio_num_t sda;                /**< 数据引脚 */
    esp_err_t init_flag;           /**< 总线初始化结果 */
    i2c_master_bus_handle_t bus_handle; /**< 主总线句柄 */
} i2c_obj_t;

extern i2c_obj_t iic_master[I2C_NUM_MAX];

/* 引脚与相关参数定义 */
#define IIC_FREQ                        400000
#define IIC1_SCL_GPIO_PIN               GPIO_NUM_4                                                      /* IIC1_SCL引脚 */
#define IIC1_SDA_GPIO_PIN               GPIO_NUM_5                                                      /* IIC1_SDA引脚 */
#define IIC0_SDA_GPIO_PIN               GPIO_NUM_41                                                     /* IIC0_SDA引脚 */
#define IIC0_SCL_GPIO_PIN               GPIO_NUM_42

/**
 * @brief 初始化指定 I²C 主总线；已初始化时复用原句柄。
 * @param iic_port I²C 控制器编号。
 * @retval i2c_obj_t 总线端口、引脚和句柄信息。
 */
i2c_obj_t iic_init(uint8_t iic_port);
