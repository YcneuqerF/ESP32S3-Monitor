#pragma once

#include <stddef.h>

/** @brief Menu entries; UI navigation owns the selected index. */
typedef enum {
    MENU_ITEM_RECEIVER,
    MENU_ITEM_SENSOR,
    MENU_ITEM_WIFI,
    MENU_ITEM_OTA,
    MENU_ITEM_HOME,
    MENU_ITEM_COUNT
} menu_item_t;

/** @brief Draw the menu page; all LCD calls run in the UI task.
 * @param selected currently highlighted menu item.
 * @retval no return value.
 */
void menu_display_draw(menu_item_t selected);

/** @brief 只重画旧的选中项和新的选中项，不移除其余菜单内容。 */
void menu_display_update_selection(menu_item_t previous, menu_item_t selected);