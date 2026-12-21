#include "ble_command.h"

#include <string.h>

#include "ui_display.h"
#include "xl9555.h"

/** @brief Map a BLE menu command to the existing UI key event.
 * @param data Command bytes without a required terminator.
 * @param length Number of bytes available in data.
 * @retval true if the UI accepted the command; false for unknown commands or a full queue.
 */
bool ble_command_dispatch(const uint8_t *data, size_t length)
{
    if (data == NULL) {
        return false;
    }
    
    uint8_t key;
    if (length == 2U && memcmp(data, "up", 2U) == 0) {
        key = KEY3_PRES;
    } else if (length == 4U && memcmp(data, "down", 4U) == 0) {
        key = KEY1_PRES;
    } else if (length == 5U && memcmp(data, "enter", 5U) == 0) {
        key = KEY2_PRES;
    } else if (length == 4U && memcmp(data, "back", 4U) == 0) {
        key = KEY0_PRES;
    } else {
        return false;
    }

    return ui_post(&(ui_event_t){
        .type = UI_EVENT_KEY,
        .value.key.code = key,
    });
}
