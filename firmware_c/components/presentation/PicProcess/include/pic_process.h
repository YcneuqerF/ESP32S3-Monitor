#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "esp_err.h"

/* Call after lcd_init(). Mounts the named FAT partition as FatFs drive 0
 * and prepares the existing BMP/JPEG/PNG/GIF decoders. */
esp_err_t pic_process_init(const char *partition_label);

/* Paths use the FatFs drive syntax, for example "0:/1.png". */
bool pic_process_exists(const char *path);

/* Returns an existing image index, wrapping in direction (+1 or -1).
 * Pass -1 and +1 to find the first entry. Returns -1 when none exist. */
int pic_process_next(const char *const paths[], size_t count,
                     int current, int direction);

/* Clears the LCD and displays an image. Returns false if a PNG cannot decode. */
bool pic_process_show_fullscreen(const char *path);
