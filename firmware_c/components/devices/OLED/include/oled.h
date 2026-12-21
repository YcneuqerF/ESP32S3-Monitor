#pragma once

#include <stdint.h>

#include "driver/gpio.h"
#include "xl9555.h"

#define OLED8080_WIDTH          128
#define OLED8080_HEIGHT         64
#define OLED8080_PAGE_COUNT     (OLED8080_HEIGHT / 8)

#define OLED8080_CMD            0
#define OLED8080_DATA           1

/* P2/P6 OLED/CAMERA connector mapping on the DNESP32S3 board. */
#define OLED8080_D0_PIN         GPIO_NUM_4
#define OLED8080_D1_PIN         GPIO_NUM_5
#define OLED8080_D2_PIN         GPIO_NUM_6
#define OLED8080_D3_PIN         GPIO_NUM_7
#define OLED8080_D4_PIN         GPIO_NUM_15
#define OLED8080_D5_PIN         GPIO_NUM_16
#define OLED8080_D6_PIN         GPIO_NUM_17
#define OLED8080_D7_PIN         GPIO_NUM_18

#define OLED8080_DC_PIN         GPIO_NUM_38
#define OLED8080_RD_PIN         GPIO_NUM_39
#define OLED8080_CS_PIN         GPIO_NUM_47
#define OLED8080_WR_PIN         GPIO_NUM_48

#define OLED8080_RST(level)     xl9555_pin_write(OV_RESET_IO, (level) ? 1 : 0)

extern uint8_t OLED8080_GRAM[OLED8080_WIDTH][OLED8080_PAGE_COUNT];

/**
 * @brief 初始化 8080 并口 OLED 的 GPIO 和显示控制器。
 * @retval 无。
 */
void oled8080_init(void);

// void oled8080_write_byte(uint8_t value, uint8_t is_data); /* oled.c 内部使用 */

/**
 * @brief 将显存缓冲区刷新到 OLED。
 * @retval 无。
 */
void oled8080_refresh_gram(void);

// void oled8080_draw_point(uint8_t x, uint8_t y, uint8_t dot); /* oled.c 内部使用 */

// void oled8080_fill(uint8_t fill_data); /* oled.c 内部使用 */

// void oled8080_clear(void); /* oled.c 内部使用 */

/* void oled8080_show_char(uint8_t x, uint8_t y, uint8_t chr,
                           uint8_t size, uint8_t mode); */ /* oled.c 内部使用 */

/**
 * @brief 在显存中绘制字符串，超出屏幕宽度时自动换行。
 * @param x [in] 起始横坐标。
 * @param y [in] 起始纵坐标。
 * @param str [in] 以零结尾的字符串。
 * @param size [in] 字体高度，可选 12、16 或 24。
 * @retval 无。
 */
void oled8080_show_string(uint8_t x, uint8_t y, const char *str,
                          uint8_t size);

/**
 * @brief 在显存中按指定位数绘制无符号整数。
 * @param x [in] 起始横坐标。
 * @param y [in] 起始纵坐标。
 * @param num [in] 要显示的数值。
 * @param len [in] 显示位数。
 * @param size [in] 字体高度，可选 12、16 或 24。
 * @retval 无。
 */
void oled8080_show_num(uint8_t x, uint8_t y, uint32_t num,
                       uint8_t len, uint8_t size);

/**
 * @brief 打开 OLED 显示。
 * @retval 无。
 */
void oled8080_on(void);

/**
 * @brief 关闭 OLED 显示。
 * @retval 无。
 */
void oled8080_off(void);
