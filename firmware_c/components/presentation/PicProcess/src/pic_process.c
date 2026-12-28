#include "pic_process.h"

#include <limits.h>
#include <string.h>

#include "esp_log.h"
#include "esp_vfs_fat.h"
#include "ff.h"
#include "lcd.h"
#include "piclib.h"
#include "png.h"

static const char *TAG = "pic_process";
static bool initialized;

/**
 * @brief Mount the read-only FAT image partition and initialize image decoding.
 * @param partition_label FAT partition label in the partition table.
 * @retval ESP_OK on success; an ESP_ERR_* code on failure.
 * @note This partition is mounted read-only; its label must match the partition table.
 */
esp_err_t pic_process_init(const char *partition_label)
{
    if (partition_label == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (initialized) {
        return ESP_OK;
    }

    /* 设置 esp_vfs_fat_mount_config_t  */
    const esp_vfs_fat_mount_config_t mount_config = {
        .format_if_mount_failed = false,
        .max_files = 4,
        .allocation_unit_size = 4096,   /* 4096正好是ESP32 Flash的擦除单位 */
    };
    /* 挂载路径 '/flash' */
    esp_err_t err = esp_vfs_fat_spiflash_mount_ro("/flash", partition_label,
                                                   &mount_config);
    /**  esp_vfs_fat_spiflash_mount_ro               用于不带磨损均衡的只读SPI flash分区
     *   esp_vfs_fat_spiflash_mount_rw_wl            用于带磨损均衡的SPI flash分区
     *   esp_vfs_fat_sdmmc_mount/esp_vfs_sdspi_mount 用于SD卡
     * 
     *   磨损均衡：Flash每个扇区擦写次数有限，磨损均衡负责把写分散到不同的扇区，以此来保证每个扇区的磨损都差不多
     *   在本工程中，因为只是读取图片不会写，所以用不带磨损均衡的api
     */
    
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Flash FAT mount failed: %s", esp_err_to_name(err));
        return err;
    }
    /** 初始化图片解码库
     * 接着把lcd_draw_pixel等api传入，让图片能画在lcd上
     */
    piclib_init();      
    initialized = true;
    return ESP_OK;
}

/**
 * @brief Check whether a regular image file exists in the mounted volume.
 * @param path file path.
 * @retval true if a regular file exists; false otherwise.
 */
bool pic_process_exists(const char *path)
{
    FILINFO info;
    // f_stat判断当前文件是否存在，并且不是目录
    return initialized && path != NULL &&
           f_stat(path, &info) == FR_OK && (info.fattrib & AM_DIR) == 0;
}

/**
 * @brief Find the next existing image path, wrapping at either end.
 * @param paths candidate file paths.
 * @param count number of entries.
 * @param current current path index, or -1 before selection.
 * @param direction search direction, +1 or -1.
 * @retval index of the next existing image; -1 if none or arguments are invalid.
 */
int pic_process_next(const char *const paths[], size_t count,
                     int current, int direction)
{
    if (paths == NULL || count == 0 || count > INT_MAX ||
        current < -1 || current >= (int)count ||
        (direction != 1 && direction != -1)) {
        return -1;
    }

    int index = current;
    for (size_t step = 0; step < count; ++step) {
        index += direction;
        if (index < 0) {
            index = (int)count - 1;
        } else if (index >= (int)count) {
            index = 0;
        }
        if (pic_process_exists(paths[index])) {
            return index;
        }
    }
    return -1;
}

/**
 * @brief Decode and draw an image across the LCD.
 * @param path file path.
 * @retval true if an image was selected and drawing was attempted; false if missing or PNG decoding failed.
 * @note The JPEG/BMP decoder does not report all decoding failures to this wrapper.
 */
bool pic_process_show_fullscreen(const char *path)
{
    if (!pic_process_exists(path)) {
        ESP_LOGW(TAG, "Image not found: %s", path != NULL ? path : "(null)");
        return false;
    }

    lcd_clear(BLACK);
    ESP_LOGI(TAG, "Displaying %s", path);
    size_t length = strlen(path);
    if (length >= 4 && strcmp(path + length - 4, ".png") == 0) {
        return png_decode(path, lcd_self.width, lcd_self.height) != 0;
    }
    /* BMP/JPEG/PNG decoders return elapsed ticks, not an error code. */
    piclib_ai_load_picfile((char *)path, 0, 0, lcd_self.width, lcd_self.height);
    return true;
}
