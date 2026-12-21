#include "oled.h"
#include "oledfont.h"

#include <stddef.h>
#include <string.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define OLED8080_TAG "OLED8080"

static const gpio_num_t oled8080_data_pins[8] = {
    OLED8080_D0_PIN,
    OLED8080_D1_PIN,
    OLED8080_D2_PIN,
    OLED8080_D3_PIN,
    OLED8080_D4_PIN,
    OLED8080_D5_PIN,
    OLED8080_D6_PIN,
    OLED8080_D7_PIN,
};

uint8_t OLED8080_GRAM[OLED8080_WIDTH][OLED8080_PAGE_COUNT];

/**
 * @brief 将一个字节设置到 OLED 的八位并行数据线上。
 * @param value [in] 要输出的数据字节。
 * @retval 无。
 */
static inline void oled8080_set_data_bus(uint8_t value)
{
    for (uint8_t bit = 0; bit < 8; bit++)
    {
        gpio_set_level(oled8080_data_pins[bit], (value >> bit) & 0x01U);
    }
}

/**
 * @brief 向 OLED 写入一个命令或数据字节。
 * @param value [in] 要写入的字节。
 * @param is_data [in] OLED8080_DATA 为数据，OLED8080_CMD 为命令。
 * @retval 无。
 */
static void oled8080_write_byte(uint8_t value, uint8_t is_data)
{
    gpio_set_level(OLED8080_CS_PIN, 0);
    gpio_set_level(OLED8080_DC_PIN, is_data ? 1 : 0);
    gpio_set_level(OLED8080_RD_PIN, 1);
    gpio_set_level(OLED8080_WR_PIN, 0);
    oled8080_set_data_bus(value);
    gpio_set_level(OLED8080_WR_PIN, 1);
    gpio_set_level(OLED8080_CS_PIN, 1);
}

/**
 * @brief Oled8080 on.
 * @retval no return value.
 */
void oled8080_on(void)
{
    oled8080_write_byte(0x8D, OLED8080_CMD);
    oled8080_write_byte(0x14, OLED8080_CMD);
    oled8080_write_byte(0xAF, OLED8080_CMD); // 0xAF 开启显示
}

/**
 * @brief Oled8080 off.
 * @retval no return value.
 */
void oled8080_off(void)
{
    oled8080_write_byte(0x8D, OLED8080_CMD);
    oled8080_write_byte(0x10, OLED8080_CMD);
    oled8080_write_byte(0xAE, OLED8080_CMD); // 0xAE 关闭显示
}

/**
 * @brief Oled8080 refresh gram.
 * @retval no return value.
 */
void oled8080_refresh_gram(void)
{
    for (uint8_t page = 0; page < OLED8080_PAGE_COUNT; page++)
    {
        oled8080_write_byte((uint8_t)(0xB0U + page), OLED8080_CMD);
        oled8080_write_byte(0x00, OLED8080_CMD);
        oled8080_write_byte(0x10, OLED8080_CMD);

        for (uint8_t column = 0; column < OLED8080_WIDTH; column++)
        {
            oled8080_write_byte(OLED8080_GRAM[column][page], OLED8080_DATA);
        }
    }
}

/**
 * @brief 设置显存中的一个像素。
 * @param x [in] 横坐标。
 * @param y [in] 纵坐标。
 * @param dot [in] 非零点亮，零熄灭。
 * @retval 无。
 */
static void oled8080_draw_point(uint8_t x, uint8_t y, uint8_t dot)
{
    if (x >= OLED8080_WIDTH || y >= OLED8080_HEIGHT)
    {
        return;
    }

    uint8_t mask = (uint8_t)(1U << (y & 0x07U));
    if (dot)
    {
        OLED8080_GRAM[x][y >> 3] |= mask;
    }
    else
    {
        OLED8080_GRAM[x][y >> 3] &= (uint8_t)~mask;
    }
}

/**
 * @brief 用指定字节填充显存并立即刷新。
 * @param fill_data [in] 每个显存字节的填充值。
 * @retval 无。
 */
static void oled8080_fill(uint8_t fill_data)
{
    memset(OLED8080_GRAM, fill_data, sizeof(OLED8080_GRAM));
    oled8080_refresh_gram();
}

/**
 * @brief 清空 OLED 显示内容。
 * @retval 无。
 */
static void oled8080_clear(void)
{
    oled8080_fill(0x00);
}

/**
 * @brief 在显存中绘制一个 ASCII 字符。
 * @param x [in] 起始横坐标。
 * @param y [in] 起始纵坐标。
 * @param chr [in] 要绘制的字符。
 * @param size [in] 字体高度，可选 12、16 或 24。
 * @param mode [in] 非零为点亮字符像素，零为反色。
 * @retval 无。
 */
static void oled8080_show_char(uint8_t x, uint8_t y, uint8_t chr,
                        uint8_t size, uint8_t mode)
{
    const uint8_t *font = NULL;
    uint8_t y_start = y;
    uint8_t bytes_per_char;

    if (chr < ' ' || chr > '~')
    {
        chr = '?';
    }
    chr = (uint8_t)(chr - ' ');

    switch (size)
    {
        case 12:
            font = atk_asc2_1206[chr];
            break;
        case 16:
            font = atk_asc2_1608[chr];
            break;
        case 24:
            font = atk_asc2_2412[chr];
            break;
        default:
            return;
    }

    bytes_per_char = (uint8_t)((size / 8U + ((size % 8U) ? 1U : 0U)) *
                               (size / 2U));

    for (uint8_t index = 0; index < bytes_per_char; index++)
    {
        uint8_t bits = font[index];

        for (uint8_t bit = 0; bit < 8; bit++)
        {
            oled8080_draw_point(x, y, (bits & 0x80U) ? mode : !mode);
            bits <<= 1;
            y++;

            if ((uint8_t)(y - y_start) == size)
            {
                y = y_start;
                x++;
                break;
            }
        }
    }
}

/**
 * @brief Oled8080 show string.
 * @param x horizontal coordinate.
 * @param y vertical coordinate.
 * @param str null-terminated text.
 * @param size font size in pixels.
 * @retval no return value.
 */
void oled8080_show_string(uint8_t x, uint8_t y, const char *str,
                          uint8_t size)
{
    if (str == NULL || (size != 12 && size != 16 && size != 24))
    {
        return;
    }

    uint8_t char_width = size / 2U;
    while (*str != '\0')
    {
        if (x + char_width > OLED8080_WIDTH)
        {
            x = 0;
            y = (uint8_t)(y + size);
        }
        if (y + size > OLED8080_HEIGHT)
        {
            break;
        }

        oled8080_show_char(x, y, (uint8_t)*str, size, 1);
        x = (uint8_t)(x + char_width);
        str++;
    }
}

/**
 * @brief 计算十的非负整数次幂。
 * @param exponent [in] 指数。
 * @retval 计算结果，超出 uint32_t 范围时按整数运算规则回绕。
 */
static uint32_t oled8080_pow10(uint8_t exponent)
{
    uint32_t result = 1;

    while (exponent--)
    {
        result *= 10U;
    }
    return result;
}

/**
 * @brief Oled8080 show num.
 * @param x horizontal coordinate.
 * @param y vertical coordinate.
 * @param num number to display.
 * @param len buffer length in bytes.
 * @param size font size in pixels.
 * @retval no return value.
 */
void oled8080_show_num(uint8_t x, uint8_t y, uint32_t num,
                       uint8_t len, uint8_t size)
{
    uint8_t nonzero_seen = 0;
    uint8_t char_width = size / 2U;

    if (len == 0 || (size != 12 && size != 16 && size != 24))
    {
        return;
    }

    for (uint8_t index = 0; index < len; index++)
    {
        uint8_t digit = (uint8_t)((num /
                          oled8080_pow10((uint8_t)(len - index - 1U))) % 10U);

        if (!nonzero_seen && index < len - 1U && digit == 0)
        {
            oled8080_show_char((uint8_t)(x + index * char_width),
                               y, ' ', size, 1);
        }
        else
        {
            nonzero_seen = 1;
            oled8080_show_char((uint8_t)(x + index * char_width), y,
                               (uint8_t)('0' + digit), size, 1);
        }
    }
}

/**
 * @brief Oled8080 init.
 * @retval no return value.
 */
void oled8080_init(void)
{
    uint64_t output_mask = (1ULL << OLED8080_DC_PIN) |
                           (1ULL << OLED8080_RD_PIN) |
                           (1ULL << OLED8080_CS_PIN) |
                           (1ULL << OLED8080_WR_PIN);

    for (uint8_t bit = 0; bit < 8; bit++)
    {
        output_mask |= 1ULL << oled8080_data_pins[bit];
    }
    /* 配置 D0～D7、CS、WR、RD 和 DC 的 GPIO 工作模式 */ 
    const gpio_config_t gpio_config_output = {
        .pin_bit_mask = output_mask,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    // 推挽输出，上拉和下拉都失能
 
    esp_err_t err = gpio_config(&gpio_config_output);
    if (err != ESP_OK)
    {
        ESP_LOGE(OLED8080_TAG, "GPIO configuration failed: %s",
                 esp_err_to_name(err));
        return;
    }

    gpio_set_level(OLED8080_CS_PIN, 1);
    gpio_set_level(OLED8080_WR_PIN, 1);
    gpio_set_level(OLED8080_RD_PIN, 1);
    gpio_set_level(OLED8080_DC_PIN, 0);
    oled8080_set_data_bus(0x00);

    /* 硬件复位 */
    OLED8080_RST(1);
    OLED8080_RST(0);
    vTaskDelay(pdMS_TO_TICKS(100));
    OLED8080_RST(1);
    vTaskDelay(pdMS_TO_TICKS(100));

    static const uint8_t init_commands[] = {
        0xAE,
        0xD5, 0x80,
        0xA8, 0x3F,
        0xD3, 0x00,
        0x40,
        0x8D, 0x14,
        0x20, 0x02,
        0xA1,       /* Mirror columns left-to-right. */
        0xC8,       /* Reverse COM scan to flip the image vertically. */
        0xDA, 0x12,
        0x81, 0xEF,
        0xD9, 0xF1,
        0xDB, 0x30,
        0xA4,
        0xA6,
        0xAF,
    };

    for (size_t index = 0; index < sizeof(init_commands); index++)
    {
        oled8080_write_byte(init_commands[index], OLED8080_CMD);
    }

    oled8080_clear();
}
