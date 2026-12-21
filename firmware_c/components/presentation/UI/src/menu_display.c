#include "menu_display.h"

#include <stdbool.h>

#include "lcd.h"

static const char *const menu_labels[MENU_ITEM_COUNT] = {
    "IR / BLE DATA",
    "AP3216C SENSOR",
    "OTA UPDATE",
    "RETURN HOME",
};

/** @brief Draw the menu page; all LCD calls run in the UI task.
 * @param selected currently highlighted menu item.
 * @retval no return value.
 */
void menu_display_draw(menu_item_t selected)
{
    lcd_clear(WHITE);
    LCD_SHOW_TITLE_ON_2P4("MAIN MENU", DARKBLUE);
    lcd_fill(24, 39, 295, 40, LGRAY);

    for (int i = 0; i < MENU_ITEM_COUNT; ++i) {
        const uint16_t y = (uint16_t)(50 + i * 40);
        const bool active = i == (int)selected;
        /* lcd_show_string() 使用白色字符背景；选中项只画边框，避免白字消失。 */
        if (active) {
            lcd_draw_rectangle(26, y - 4, 294, y + 32, DARKBLUE);
            lcd_fill(26, y - 4, 30, y + 32, DARKBLUE);
        }
        lcd_show_string(38, y + 4, 245, 24, 16,
                        (char *)menu_labels[i], active ? DARKBLUE : BLACK);
    }
    lcd_show_string(26, 215, 278, 16, 16,
                    "K3 UP  K1 DOWN  K2 OK  K0 BACK", GRAY);
}
