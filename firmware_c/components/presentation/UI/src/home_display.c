#include "home_display.h"

#include "lcd.h"
#include "pic_process.h"
/**
* @note 关于这里为什么盘符是0: 。本demo中图片存在assets中，0:/home.png 是ESP32 运行时访问镜像内文件的路径。
它们指向的是同一张图片在两个阶段的位置。
工作流程：
firmware_c/assets/home.png
  → 构建时打包进 images.bin
  → 烧录到名为 images 的 FAT 分区
  → 运行时读取 0:/home.png
cmakelists中会把assets中的内容放到FAT镜像的根目录

注：目前这样写能工作，但 0: 依赖逻辑盘分配顺序；将来若先挂载别的 FAT 设备，就不能再假定图片分区一定是 0:
*/
static const char *const home_images[] = {
    "0:/home.jpg",
    "0:/home.jpeg",
    "0:/home.png",
};

/** @brief Draw the startup page. The first available image wins.
 * @retval no return value.
 */
void home_display_draw(void)
{
    /* 遍历home_images数组中对应名字的图片 */
    for (size_t i = 0; i < sizeof(home_images) / sizeof(home_images[0]); ++i) {
        if (pic_process_exists(home_images[i])) {   /* 当前图片是否存在 */
            if (pic_process_show_fullscreen(home_images[i])) {
                return;
            }
        }
    }
    /* 如果图片显示不成功，则显示下面的文字 */
    lcd_clear(WHITE);
    LCD_SHOW_TITLE_ON_2P4("ESP32-S3 Demo", DARKBLUE);
    lcd_fill(24, 42, 295, 43, LGRAY);
    lcd_show_string(42, 93, 248, 24, 16, "Place home.jpg in assets", BLUE);
    lcd_show_string(58, 205, 220, 16, 16, "Press any key for menu", GRAY);
}
