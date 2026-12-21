#pragma once

#include <stddef.h>

/** @brief Menu entries; UI navigation owns the selected index. */
typedef enum {
    MENU_ITEM_RECEIVER,
    MENU_ITEM_SENSOR,
    MENU_ITEM_OTA,
    MENU_ITEM_HOME,
    MENU_ITEM_COUNT
} menu_item_t;

/** @brief Draw the whole menu with the selected item highlighted. */
void menu_display_draw(menu_item_t selected);
