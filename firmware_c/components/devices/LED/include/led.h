#pragma once

#include "driver/gpio.h"

#define LED_GPIO_PIN    GPIO_NUM_1  /* LED连接的GPIO端口 */

/**
 * @brief LED GPIO 输出电平。
 */
enum GPIO_OUTPUT_STATE
{
    PIN_RESET, /**< 低电平 */
    PIN_SET    /**< 高电平 */
};

/* LED端口定义 */
#define LED(x)          do { x ?                                      \
                             gpio_set_level(LED_GPIO_PIN, PIN_SET) :  \
                             gpio_set_level(LED_GPIO_PIN, PIN_RESET); \
                        } while(0)  /* LED翻转 */

/* LED取反定义 */
#define LED_TOGGLE()    do { gpio_set_level(LED_GPIO_PIN, !gpio_get_level(LED_GPIO_PIN)); } while(0)  /* LED翻转 */

/* 函数声明*/
/**
 * @brief 配置 LED GPIO 为输入输出模式，并将 LED 置于关闭状态。
 * @retval 无。
 */
void led_init(void);
