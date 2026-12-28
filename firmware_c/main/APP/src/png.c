/**
 ****************************************************************************************************
 * @file        png.c
 * @author      正点原子团队(ALIENTEK)
 * @version     V1.0
 * @date        2023-12-01
 * @brief       图片解码-png解码 代码
 * @license     Copyright (c) 2020-2032, 广州市星翼电子科技有限公司
 ****************************************************************************************************
 * @attention
 *
 * 实验平台:正点原子 ESP32-S3 开发板
 * 在线视频:www.yuanzige.com
 * 技术论坛:www.openedv.com
 * 公司网址:www.alientek.com
 * 购买地址:openedv.taobao.com
 *
 ****************************************************************************************************
 */

#include "png.h"

/** @brief One LCD scanline kept while pngle decodes the image. */
typedef struct {
    uint16_t *row;
    uint16_t width;
    uint16_t x_offset;
    uint16_t y_offset;
    int row_y;
    bool finished;
    bool unsupported;
} png_output_t;

/** @brief Send a completed scanline to the LCD.
 * @param output PNG row output state.
 * @retval no return value.
 */
static void png_flush_row(const png_output_t *output)
{
    if (output->row_y >= 0 && output->width > 0) {
        pic_phy.multicolor(output->x_offset,
                           output->y_offset + output->row_y,
                           output->width, 
                           output->row);
    }
}

/**
 * @brief       PNG解码数据存储到指定存储区
 * @param       pngle   : PNG句柄
 * @param       w       : 宽度
 * @param       h       : 高度
 * @retval      无
 */
static void png_init(pngle_t *pngle, uint32_t w, uint32_t h)
{
    png_output_t *output = pngle->user_data;
    pngle->imageWidth = w;
    pngle->imageHeight = h;
    pngle->reduction = false;
    pngle->scale_factor = 1.0;

    /* 计算折减 */
    if (pngle->screenWidth < pngle->imageWidth || pngle->screenHeight < pngle->imageHeight)
    {
        pngle->reduction = true;
        double factorWidth = (double)pngle->screenWidth / (double)pngle->imageWidth;
        double factorHeight = (double)pngle->screenHeight / (double)pngle->imageHeight;
        pngle->scale_factor = factorWidth;
        if (factorHeight < factorWidth) pngle->scale_factor = factorHeight;
        pngle->imageWidth = pngle->imageWidth * pngle->scale_factor;
        pngle->imageHeight = pngle->imageHeight * pngle->scale_factor;
    }
    output->width = pngle->imageWidth;
    output->x_offset = (pngle->screenWidth - output->width) / 2U;
    output->y_offset = (pngle->screenHeight - pngle->imageHeight) / 2U;
    output->unsupported = pngle->hdr.interlace != 0;
}

/**
 * @brief 将解码得到的 PNG 像素写入当前 LCD 扫描行缓冲区。
 * @param pngle [in] PNG 解码器句柄。
 * @param x [in] 像素横坐标。
 * @param y [in] 像素纵坐标。
 * @param w [in] 像素块宽度。
 * @param h [in] 像素块高度。
 * @param rgba [in] RGBA 像素值。
 * @retval 无。
 */
static void png_draw(pngle_t *pngle, uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint8_t rgba[4])
{
    png_output_t *output = pngle->user_data;
    if (output->unsupported) {
        return;
    }
    uint32_t _x = x;
    uint32_t _y = y;

    if (pngle->reduction)
    {
        _x = x * pngle->scale_factor;
        _y = y * pngle->scale_factor;
    }

    if (_y < pngle->imageHeight && _x < output->width)
    {
        if (output->row_y != (int)_y) {
            /* 跨行时（即已经解码完一行时） */
            png_flush_row(output);
            memset(output->row, 0, output->width * sizeof(output->row[0]));
            output->row_y = (int)_y;
        }
        output->row[_x] = rgb565(rgba[0], rgba[1], rgba[2]);
    }
}

/**
 * @brief       PNG解码完成回调函数
 * @param       pngle   : PNG句柄
 * @retval      无
 */
static void png_finish(pngle_t *pngle)
{
    png_output_t *output = pngle->user_data;
    png_flush_row(output);
    output->finished = true;
    ESP_LOGI(__FUNCTION__, "png_finish");
}

/**
 * @brief       PNG图片解码
 * @param       filename      : 包含路径的文件名(.bmp/.jpg/.jpeg/.gif/.png等)
 * @param       width, height : 显示区域
 * @retval      返回BMP解码速度
 */
TickType_t png_decode(const char *filename, int width, int height)
{
    const TickType_t startTick = xTaskGetTickCount();
    char buf[1024];
    size_t remain = 0;
    double display_gamma = 2.2;
    FIL file = {0};
    FIL *fp = &file;
    FRESULT result = f_open(fp, (const TCHAR *)filename, FA_READ);
    if (result != FR_OK) {
        ESP_LOGE(__FUNCTION__, "Cannot open %s: FatFs error %d", filename, result);
        return 0;
    }

    /* 初始化解码库并设置回调函数 */
    pngle_t *pngle = pngle_new(width, height);
    if (pngle == NULL) {
        ESP_LOGE(__FUNCTION__, "Not enough heap for PNG decoder");
        f_close(fp);
        return 0;
    }
    png_output_t output = {.row_y = -1};
    /* 申请 一行像素 缓冲 */
    output.row = calloc((size_t)width, sizeof(output.row[0]));
    if (output.row == NULL) {
        ESP_LOGE(__FUNCTION__, "Not enough heap for PNG scanline");
        f_close(fp);
        pngle_destroy(pngle, width, height);
        return 0;
    }
    pngle->user_data = &output;
    /* 注册三个回调函数 */
    pngle_set_init_callback(pngle, png_init);
    pngle_set_draw_callback(pngle, png_draw);
    pngle_set_done_callback(pngle, png_finish);
    pngle_set_display_gamma(pngle, display_gamma);

    while (!f_eof(fp)) {
        if (remain >= sizeof(buf)) {
            ESP_LOGE(__FUNCTION__, "PNG input buffer exceeded");
            goto decode_error;
        }
        UINT len = 0;
        /* 循环读取，读最多1024字节 */
        result = f_read(fp, buf + remain, sizeof(buf) - remain, &len);
        if (result != FR_OK || len == 0) {
            ESP_LOGE(__FUNCTION__, "PNG read failed: FatFs error %d", result);
            goto decode_error;
        }
        /* 交给解码器，返回是实际消费的字节数fed */
        int fed = pngle_feed(pngle, buf, remain + len);
        if (fed < 0) {
            ESP_LOGE(__FUNCTION__, "PNG decode failed: %s", pngle_error(pngle));
            goto decode_error;
        }
        remain += len;
        remain -= (size_t)fed;
        if (remain > 0) {
            /* 未消费的剩余字节接到缓冲开头 */
            memmove(buf, buf + fed, remain);
        }
        /* 解码完一行，png_draw把像素写入到output中 */
    }

    if (!output.finished || output.unsupported) {
        ESP_LOGE(__FUNCTION__, "PNG end: size=%lu pos=%lu buffered=%u state=%u",
                 (unsigned long)f_size(fp), (unsigned long)f_tell(fp),
                 (unsigned)remain, (unsigned)pngle->state);
        if (output.unsupported) {
            ESP_LOGE(__FUNCTION__, "Interlaced PNG is not supported by scanline output");
        } else {
            ESP_LOGE(__FUNCTION__, "PNG data ended before IEND");
        }
        goto decode_error;
    }
    free(output.row);
    f_close(fp);
    pngle_destroy(pngle, width, height);

    TickType_t diffTick = xTaskGetTickCount() - startTick;
    ESP_LOGI(__FUNCTION__, "elapsed time[ms]:%"PRIu32,diffTick*portTICK_PERIOD_MS);
    return diffTick == 0 ? 1 : diffTick;

decode_error:
    free(output.row);
    f_close(fp);
    pngle_destroy(pngle, width, height);
    return 0;
}
