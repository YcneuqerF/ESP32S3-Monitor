#include "oled_display.h"

#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "oled.h"
#include "system_monitor.h"

#define OLED_DISPLAY "OLED_DISPLAY"
#define OLED_TITLE "INFORMATION DISPLAY"
#define OLED_FONT_SIZE 12U
#define OLED_LINE_CHARS (OLED8080_WIDTH / (OLED_FONT_SIZE / 2U))
#define OLED_REFRESH_MS 1000U
#define OLED_VALID_TIME_EPOCH ((time_t)1577836800) /* 2020-01-01 00:00:00 UTC */

// static function is visiable(link) only in this .c file 

/**
 * @brief 在蓝色区域的指定行绘制补齐宽度的文本。
 * @param y [in] 行起始纵坐标，使用 16、28、40 或 52。
 * @param text [in] 要显示的文本。
 * @retval 无。
 * @note 黄色区域为 y=0..15，蓝色区域为 y=16..63。
 */
static void oled_draw_line(uint8_t y, const char *text)
{
    char padded[OLED_LINE_CHARS + 1U];
    snprintf(padded, sizeof(padded), "%-*.*s", OLED_LINE_CHARS,
             OLED_LINE_CHARS, text);
    oled8080_show_string(0, y, padded, OLED_FONT_SIZE);
}

/**
 * @brief 采集状态并更新 OLED 蓝色区域中的四行信息。
 * @retval 无。
 */
static void displayinfo(void)
{
    const DeviceStatus status = system_monitor_collect();
    const unsigned long uptime_seconds = (unsigned long)(status.uptimeMs / 1000U);
    char line[32];

    /* 第一行：显示设备启动后的运行时长，单位为天、时、分、秒。 */
    snprintf(line, sizeof(line), "UP %03luD %02lu:%02lu:%02lu",
             uptime_seconds / 86400U, /* 已运行的整天数 */
             (uptime_seconds / 3600U) % 24U, /* 当天已运行的小时数 */
             (uptime_seconds / 60U) % 60U, /* 当前小时内的分钟数 */
             uptime_seconds % 60U); /* 当前分钟内的秒数 */
    oled_draw_line(16, line);

    /* 第二行：显示当前空闲堆内存及启动以来的最低空闲堆内存。 */
    snprintf(line, sizeof(line), "HEAP %luK MIN %luK",
             (unsigned long)(status.memory.freeHeap / 1024U), /* 当前空闲堆内存，单位 KiB */
             (unsigned long)(status.memory.minimumFreeHeap / 1024U)); /* 历史最低空闲堆内存，单位 KiB */
    oled_draw_line(28, line);

    /* 第三行：显示 CPU 主频和芯片内部温度。 */
    snprintf(line, sizeof(line), "CPU %luM TEMP %.1fC", 
             (unsigned long)status.cpu.frequencyMHz,  /* CPU 主频，单位 MHz */
             (double)status.temperature);  /* 芯片内部温度，单位摄氏度 */
    oled_draw_line(40, line);

    /* 第四行：显示当前本地日期和时间，未校时时提示 TIME NOT SET。
    注：因为ESP32的系统时钟是整个系统共享的资源，所以在telemetry_service中解码的qt时间帧，无需传到这边来
    */
    const time_t now = time(NULL); // 读取当前 Unix 时间戳，单位为秒
    struct tm local;
    if (now >= OLED_VALID_TIME_EPOCH && localtime_r(&now, &local) != NULL) {
        strftime(line, sizeof(line), "%Y-%m-%d %H:%M:%S", &local); /* 年-月-日 时:分:秒 */
    } else {
        snprintf(line, sizeof(line), "TIME NOT SET");
    }
    oled_draw_line(52, line);

    oled8080_refresh_gram();
}

/**
 * @brief 绘制黄色标题区并周期性刷新蓝色信息区。
 * @param arg [in] FreeRTOS 任务参数，未使用。
 * @retval 无。
 */
static void oled_display_task(void *arg)
{
    (void)arg;
    setenv("TZ", "CST-8", 1);
    tzset();

    const uint8_t title_x = (OLED8080_WIDTH -
                             (sizeof(OLED_TITLE) - 1U) * (OLED_FONT_SIZE / 2U)) / 2U;
    oled8080_show_string(title_x, 2, OLED_TITLE, OLED_FONT_SIZE);

    // 每OLED_REFRESH_MS毫秒更新状态
    while (true) {
        displayinfo();
        vTaskDelay(pdMS_TO_TICKS(OLED_REFRESH_MS));
    }
}

/**
 * @brief Oled display start.
 * @retval ESP_OK on success; an ESP_ERR_* code on failure.
 */
esp_err_t oled_display_start(void)
{
    return xTaskCreate(oled_display_task, "oled_display", 4096, NULL, 4, NULL) == pdPASS
               ? ESP_OK : ESP_ERR_NO_MEM;
}
