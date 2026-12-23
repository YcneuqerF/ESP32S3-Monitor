#pragma once

#include "driver/gpio.h"
#include "esp_err.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "iic.h"

/* 引脚与相关参数定义 */
// 中断，用的P5模块中的SPI_MISO口（连着GPIO13）连接xl9555的IIC_INT
#define XL9555_INT_IO               GPIO_NUM_13                     /* XL9555_INT引脚 */
#define XL9555_INT                  gpio_get_level(XL9555_INT_IO)   /* 读取XL9555_INT的电平 */

/* XL9555命令宏 */
#define XL9555_INPUT_PORT0_REG      0                               /* 输入寄存器0地址，存储了低8位IO口的电平情况 */
#define XL9555_INPUT_PORT1_REG      1                               /* 输入寄存器1地址，存储了低8位IO口的电平情况 */
#define XL9555_OUTPUT_PORT0_REG     2                               /* 输出寄存器0地址，用于设置低8位IO口 */
#define XL9555_OUTPUT_PORT1_REG     3                               /* 输出寄存器1地址，用于设置高8位IO口 */
#define XL9555_INVERSION_PORT0_REG  4                               /* 极性反转寄存器0地址 */
#define XL9555_INVERSION_PORT1_REG  5                               /* 极性反转寄存器1地址 */
#define XL9555_CONFIG_PORT0_REG     6                               /* 方向配置寄存器0地址，用于配置低8位IO口输入还是输出 */
#define XL9555_CONFIG_PORT1_REG     7                               /* 方向配置寄存器1地址，用于配置高8位IO口输入还是输出 */

// #define XL9555_ADDR                 0X20                            /* XL9555地址(左移了一位)-->请看手册（9.1. Device Address） */
#define XL9555_ADDR                 0x20 /* 新 API 使用原始 7 位地址，不包含读写位 */

// XL9555由P0和P1两组端口，每组8位，P0.0/P0.1/P1.4-P1.7 为input其他output

/* XL9555各个IO的功能 */
#define AP_INT_IO                   0x0001      /* 1 << 0   对应P0.0[input] */
#define QMA_INT_IO                  0x0002      /* 1 << 1   对应P0.1[input] */
#define SPK_EN_IO                   0x0004      /* 1 << 2   对应P0.2[output] */
#define BEEP_IO                     0x0008      /* 1 << 3   对应P0.3[output] */
#define OV_PWDN_IO                  0x0010      /* 1 << 4   对应P0.4[output] */
#define OV_RESET_IO                 0x0020      /* 1 << 5   对应P0.5[output] */
#define GBC_LED_IO                  0x0040      /* 1 << 6   对应P0.6[output] */
#define GBC_KEY_IO                  0x0080      /* 1 << 7   对应P0.7[output] */
#define LCD_BL_IO                   0x0100      /* 1 << 8   对应P1.0[output] */
#define CT_RST_IO                   0x0200      /* 1 << 9   对应P1.1[output] */
#define SLCD_RST_IO                 0x0400      /* 1 << 10  对应P1.2[output] */
#define SLCD_PWR_IO                 0x0800      /* 1 << 11  对应P1.3[output] */
#define KEY3_IO                     0x1000      /* 1 << 12  对应P1.4[input] */
#define KEY2_IO                     0x2000      /* 1 << 13  对应P1.5[input] */
#define KEY1_IO                     0x4000      /* 1 << 14  对应P1.6[input] */
#define KEY0_IO                     0x8000      /* 1 << 15  对应P1.7[input] */

#define KEY0                        xl9555_pin_read(KEY0_IO)        /* 读取KEY0引脚 */
#define KEY1                        xl9555_pin_read(KEY1_IO)        /* 读取KEY1引脚 */
#define KEY2                        xl9555_pin_read(KEY2_IO)        /* 读取KEY2引脚 */
#define KEY3                        xl9555_pin_read(KEY3_IO)        /* 读取KEY3引脚 */

#define KEY0_PRES                   1                               /* KEY0按下 */
#define KEY1_PRES                   2                               /* KEY1按下 */
#define KEY2_PRES                   3                               /* KEY2按下 */
#define KEY3_PRES                   4                               /* KEY3按下 */

#define BEEP_ONE_SHOT Beep(40U)

/* 函数声明 */

/**
 * @brief       初始化XL9555
 * @param       self [in] i2c_obj_t object，created by iic_init()
 * @retval      无
 */
void xl9555_init(i2c_obj_t self); 

/** @brief Callback invoked from the ESP32 GPIO ISR when XL9555 INT falls.
 * @param arg caller-supplied context.
 * @note Only ISR-safe operations are allowed; read XL9555 inputs from a task.
 */
typedef void (*xl9555_interrupt_callback_t)(void *arg);

/** @brief Register one listener for the shared XL9555 INT line.
 * @param callback ISR-safe callback that wakes the interested task.
 * @param arg context passed to callback.
 * @retval ESP_OK on success; ESP_ERR_INVALID_ARG for a null callback;
 *         ESP_ERR_INVALID_STATE if not initialized or already registered;
 *         another ESP_ERR_* code if GPIO setup fails.
 */
esp_err_t xl9555_interrupt_register(xl9555_interrupt_callback_t callback, void *arg);

/** @brief Disable XL9555 INT and remove its registered GPIO handler.
 * @retval ESP_OK on success or if no listener is registered; otherwise a GPIO error.
 */
esp_err_t xl9555_interrupt_unregister(void);


// uint16_t xl9555_ioconfig(uint16_t config_value); /* xl9555.c 内部使用 */


/**
 * @brief       获取某个IO状态
 * @param       pin     : 要获取状态的IO
 * @retval      此IO口的值(状态, 0/1)
 */                
int xl9555_pin_read(uint16_t pin);     

/** 
 * @brief       控制某个IO的电平
 * @param       pin     : 控制的IO
 * @param       val     : 电平
 * @retval      返回所有IO状态
 */
uint16_t xl9555_pin_write(uint16_t pin, int val);  


/**
 * @brief       读取XL9555的16位IO值
 * @param       data [out] 读取数据的存储区
 * @param       len [in] 读取数据的大小
 * @retval      ESP_OK：读取成功；其他：读取失败
 */
esp_err_t xl9555_read_byte(uint8_t* data, size_t len); 


// esp_err_t xl9555_write_byte(uint8_t reg, uint8_t *data, size_t len); /* xl9555.c 内部使用 */


/**
 * @brief       按键扫描函数
 * @param       mode:0->不连续;1->连续
 * @retval      键值, 定义如下:
 *              KEY0_PRES, 1, KEY0按下
 *              KEY1_PRES, 2, KEY1按下
 *              KEY2_PRES, 3, KEY2按下
 *              KEY3_PRES, 4, KEY3按下
 */
uint8_t xl9555_key_scan(uint8_t mode);                              /* 扫描按键值 */

/**
 * @brief 通过 XL9555 控制蜂鸣器鸣响指定时长。
 * @param gaptime [in] 鸣响持续时间，单位为毫秒。
 * @retval 无。
 */
void Beep(uint32_t gaptime);
