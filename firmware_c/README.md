# ESP32-S3 Monitor C firmware

This is the standalone C version of `../firmware`. The Qt monitor and the
serial protocol remain the same: a two-byte big-endian JSON length followed
by the UTF-8 JSON payload.

Build with an initialized ESP-IDF 6.0.2 environment:

```powershell
cd firmware_c
idf.py set-target esp32s3
idf.py build
```

If this directory was previously built for `esp32`, run `idf.py set-target esp32s3`
once to replace the old `sdkconfig` and build cache. The project
also pins `IDF_TARGET` to `esp32s3` in its CMake file.

The firmware uses UART0 at 115200 baud on TX GPIO43 and RX GPIO44, as set in
`components/system/app_config/include/app_config.h`. Confirm that these pins match
your board before flashing.

## Component layout

- `components/bus/`: I2C, SPI, and UART interfaces.
- `components/devices/`: drivers for board-connected sensors, displays, LED, and GPIO expander.
- `components/communication/`: BLE, framing protocol, and telemetry.
- `components/presentation/`: UI pages and image loading.
- `components/system/`: application configuration and system monitoring.

The device drivers above control external board hardware; they are not ESP32 on-chip peripherals.

The status command recognizes the exact payload `{"cmd":"get_status"}`.
The protocol encoder allocates a frame buffer; the telemetry sender frees it
after transmission.

## Manual UART log frames

`telemetry_log_send(level, tag, message, mode)` sends a `type: "log"` JSON frame
through the same UART0 protocol as status frames. It does not capture `ESP_LOG*`.
Choose `TELEMETRY_LOG_QUEUED` to copy the complete frame into the transmit queue,
or `TELEMETRY_LOG_DIRECT` to write it in the calling task. Both paths use the
same UART mutex, so complete frames cannot be interleaved. Use these APIs only
from tasks, after `uart_service_init()` and `telemetry_service_init()`.
Queued frames are dropped if the eight-slot transmit queue is full. The API
returns `false` in that case; `true` means accepted into the queue, not received
by Qt. Tags are limited to 32 bytes and messages to 160 UTF-8 bytes.
The Qt monitor shows log frames below device status. Its existing status view
continues to update only from `type: "status"` frames.

## LCD image partition

The 2 MB flash layout reserves a 1 MB application partition and a 960 KB
read-only FAT partition named `images`. Put a picture such as `home.jpg` or
`home.png` in `assets/`, then run `idf.py build` and `idf.py flash`. The build
creates `build/images.bin`; `idf.py flash` writes it along with the firmware.
Keep the image and other files small enough to fit in the partition.
The board's 8 MB octal PSRAM is enabled for image decoding. PNG files are
drawn one scanline at a time; use a non-interlaced PNG such as a 320x240 image.

After `lcd_init()`, call `pic_process_init("images")` to mount the partition.
The current decoder APIs use FatFs paths such as `0:/home.jpg`, and
`pic_process_show_fullscreen("0:/home.jpg")` draws the image. Keep LCD drawing
inside the display task. At boot, the LCD shows `home.jpg`, `home.jpeg`, or
`home.png` if present; otherwise it shows a text prompt. Any KEY0-KEY3 press
opens the menu. In the menu, KEY3 moves up, KEY1 moves down, KEY2 selects,
and KEY0 returns home. The IR/BLE and AP3216C pages return to the menu with
KEY0. After AP3216C initialization succeeds, a service task samples its raw
ALS, PS, and IR readings and updates the sensor page.

## BLE menu control

The custom `0x00FF` GATT service keeps `0xFF01` for the LED demo and `0xFF02`
for temperature notifications. Write one of the exact lowercase ASCII strings
`up`, `down`, `enter`, or `back` to the new write-only `0xFF03` characteristic.
They act like KEY3, KEY1, KEY2, and KEY0 respectively, including on the home
screen. Select ASCII or UTF-8 text when sending from a BLE debugging app;
there is no terminating NUL byte. A write request receives an error for an
unsupported command or if the UI cannot queue it. After flashing a changed
GATT table, reconnect and rediscover services in the phone app.
