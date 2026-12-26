#include "menu_display.h"

#include <stdbool.h>

#include "lcd.h"

/* 第i个item的y轴位置 y = 46 + 34i；5项时最后一项 y=182，选中框到 y+20=202，不与底部提示重叠 */
#define MENU_ITEM_Y(index) ((uint16_t)(46 + (int)(index) * 34))
#define MENU_BOX_LEFT   26U
#define MENU_BOX_RIGHT  294U
#define MENU_BAR_RIGHT  30U
#define MENU_LABEL_X    38U

#define MENU_ROW_SPACING 20U

static const char *const menu_labels[MENU_ITEM_COUNT] = {
    "IR / BLE DATA",
    "AP3216C SENSOR",
    "WIFI SETTING",
    "OTA UPDATE",
    "RETURN HOME",
};

/** @brief Draw one menu item; clear_area erases the previous highlight first.
 * @param item menu item to draw.
 * @param active whether the item is highlighted.
 * @param clear_area true to erase the item's whole region before drawing.
 * @retval no return value.
 * @note 高亮框 MENU_BOX_LEFT, y-4 到 MENU_BOX_RIGHT, y+20
 */
static void menu_display_draw_item(menu_item_t item, bool active, bool clear_area)
{
    const uint16_t y = MENU_ITEM_Y(item);
    if (clear_area){
        lcd_fill(MENU_BOX_LEFT, y - 4, MENU_BOX_RIGHT, y + MENU_ROW_SPACING, WHITE);
    }
    /* lcd_show_string 使用白色字符背景；选中框只画边框，避免白字消失 */
    if (active){
        lcd_draw_rectangle(MENU_BOX_LEFT, y - 4, MENU_BOX_RIGHT, y + MENU_ROW_SPACING, DARKBLUE);
        /* 左边加粗线 */
        lcd_fill(MENU_BOX_LEFT, y - 4, MENU_BAR_RIGHT, y + MENU_ROW_SPACING, DARKBLUE);
    }
    lcd_show_string(MENU_LABEL_X, y + 4, 245, 16, 16,
    (char *)menu_labels[item], active ? DARKBLUE : BLACK);
}

void menu_display_draw(menu_item_t selected)
{
    lcd_clear(WHITE);
    LCD_SHOW_TITLE_ON_2P4("MAIN MENU", DARKBLUE);
    lcd_fill(24, 39, 295, 40, LGRAY);
    
    for (int i = 0; i < MENU_ITEM_COUNT; ++i){
        menu_display_draw_item((menu_item_t)i, i == (int)selected, false);
    }
    lcd_show_string(26, 215, 278, 16, 16,
                    "K3 UP  K1 DOWN  K2 OK  K0 BACK", GRAY);    
}

/** @brief 上下移动选中项时只擦除并重画旧、新两项，避免整页 lcd_clear()。
 * @param previous previously highlighted menu item.
 * @param selected newly highlighted menu item.
 * @retval no return value.
 */
void menu_display_update_selection(menu_item_t previous, menu_item_t selected)
{
    if (previous == selected) return;

    menu_display_draw_item(previous, false, true);
    menu_display_draw_item(selected, true, true);
    
}