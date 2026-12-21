# 问题1：OLED显示的时间获取的流程是？有哪些重要的api？

**答**：OLED 显示的日期时间来自 ESP32 的**系统时钟**。系统时钟由 Qt 上位机通过 UART0 校准；OLED 自己不从串口取时间，也不使用运行时长推算日期。

## 时间从 Qt 到 OLED 的流程

```text
Qt 打开串口
  → 收到 ESP32 的第一帧数据
  → Qt 取得当前 Unix 时间戳（秒）并发送 set_time 命令帧
  → ESP32 的 command_task 接收、组帧、校验时间戳
  → settimeofday() 设置 ESP32 系统时钟
  → OLED 显示任务每秒读取系统时钟并格式化显示
```

1. Qt 的 `DeviceManager` 在串口连接后将 `timeSyncPending_` 置为 `true`。**连接成功本身并不会立刻发送时间**；收到设备的第一帧数据时，才调用 `syncTime()`。因此，设备没有发来可解析的数据帧时，也不会触发自动校时。
2. `syncTime()` 调用 `QDateTime::currentSecsSinceEpoch()` 获取 Qt 所在电脑当前的 **Unix 时间戳**，即从 1970-01-01 00:00:00 UTC 起经过的秒数。然后生成形如 `{"cmd":"set_time","epoch":1735689600}` 的 JSON，并由 `ProtocolParser::frame()` 在前面加上 **2 字节大端序负载长度**，通过 `SerialManager::send()` 发到串口。示例数字只用于说明格式。
3. 固件的 `command_task()` 通过 `uart_service_receive()` 逐字节接收，先读长度头，再读 JSON 负载。`protocol_decode()` 识别 `set_time` 命令，`protocol_decode_time()` 检查固定前缀、结尾 `}`、纯数字时间戳及取值范围，并将其转换为 `time_t`。
4. `command_task()` 把解析结果放进 `struct timeval`，调用 `settimeofday(&tv, NULL)` 设置 ESP32 的系统时钟。设置成功会输出 `System time synchronized from UART` 日志。
5. `oled_display_task()` 启动时调用 `setenv("TZ", "CST-8", 1)` 和 `tzset()`，设置显示用的时区为北京时间 UTC+8。每轮 `displayinfo()` 使用 `time(NULL)` 读取当前时间。如果时间早于 2020-01-01 UTC，或者 `localtime_r()` 转换失败，就显示 `TIME NOT SET`；否则使用 `strftime()` 格式化为 `YYYY-MM-DD HH:MM:SS`，再由 `oled_draw_line(52, line)` 绘制到蓝色区域，最后调用 `oled8080_refresh_gram()` 刷新。任务通过 `vTaskDelay()` 约每秒重复一次。

## 关键 API

| API | 作用 |
| --- | --- |
| `QDateTime::currentSecsSinceEpoch()` | Qt 获取电脑当前的 Unix 秒级时间戳。 |
| `ProtocolParser::frame()` | 给校时 JSON 添加两字节长度头。 |
| `SerialManager::send()` / `uart_service_receive()` | 分别负责 Qt 发送和 ESP32 接收串口数据。 |
| `protocol_decode()` / `protocol_decode_time()` | 识别校时命令并验证、解析时间戳。 |
| `settimeofday()` | 设置 ESP32 的系统时钟；这是校时生效的关键调用。 |
| `setenv("TZ", "CST-8", 1)` / `tzset()` | 设置本地时间转换使用的 UTC+8 时区。 |
| `time(NULL)` | OLED 显示任务读取当前系统时间。 |
| `localtime_r()` | 将 Unix 时间转换为本地日期时间；其中 `tm_year` 表示“年份减去 1900”。 |
| `strftime()` | 将日期时间格式化为 OLED 上显示的字符串。 |
| `vTaskDelay()` | 控制 OLED 显示任务的刷新间隔。 |

**注意**：`TIME NOT SET` 表示系统时钟还没有被校准到有效范围。校时后，系统时钟会随设备运行继续前进；设备重启后仍需重新校时。当前 Qt 只在每次串口连接后尝试自动校时一次，而且 `SerialManager::send()` 成功只表示串口写入已接受，代码里没有等待 ESP32 的校时确认。OLED 上方的 `UP ...` 是通过 `esp_timer_get_time()` 得到的运行时长，与日期时间是两套数据。

# 问题2：2U是多少个字节？列个表，内容是常见的这类符号的大小，比如unsigned，unsigned long等等

**答**：`2U` 的数值仍然是 **2**，后缀 `U` 表示这个整数字面量的类型是 `unsigned int`，不是“占用 2 字节”。在本项目使用的 ESP32-S3 编译器中，`sizeof(2U)` 是 **4 字节**。例如 `malloc(payload_length + 3U)` 中的 `3U` 表示数值 3；它与 `payload_length` 相加后的结果会按 C 的整数类型转换规则计算，`3U` 本身不会让 `malloc` 多分配 4 字节。

下表中的大小针对**当前 ESP32-S3 固件编译器**；C 语言并不保证 `int`、`long` 在所有平台上都具有相同字节数。`sizeof` 返回的是字节数，本平台 1 字节为 8 位。

| 写法或类型 | 含义 | 在本项目中的大小 |
| --- | --- | ---: |
| `char`、`unsigned char`、`uint8_t` | 字符或 8 位整数 | 1 字节 |
| `short`、`unsigned short`、`uint16_t` | 短整数或 16 位整数 | 2 字节 |
| `int`、`unsigned int`、`unsigned`、`uint32_t` | 整数或 32 位整数 | 4 字节 |
| `long`、`unsigned long` | 长整数；在此目标平台仍为 32 位 | 4 字节 |
| `long long`、`unsigned long long`、`uint64_t` | 64 位整数 | 8 字节 |
| `size_t`、数据指针 | 大小/地址类型 | 4 字节 |
| `float` | 单精度浮点数 | 4 字节 |
| `double` | 双精度浮点数 | 8 字节 |

常见整数字面量后缀如下；表中均以数值 `2` 为例：

| 写法 | 字面量类型 | `sizeof` 在本项目中的结果 |
| --- | --- | ---: |
| `2` | `int` | 4 字节 |
| `2U` | `unsigned int` | 4 字节 |
| `2L` | `long` | 4 字节 |
| `2UL` | `unsigned long` | 4 字节 |
| `2LL` | `long long` | 8 字节 |
| `2ULL` | `unsigned long long` | 8 字节 |

`U`/`u` 表示无符号，`L`/`l` 表示 `long`，`LL`/`ll` 表示 `long long`，可以组合；例如 `2UL`。浮点字面量是另一套规则：`2.0` 默认为 `double`（8 字节），`2.0F` 为 `float`（4 字节）。如果想让数据帧明确占 2 个字节，应使用 `uint16_t` 存储或按协议写出两个 `uint8_t`，不能依靠 `2U` 的后缀。

# 问题3：protocol_encode.c中的protocol_encode函数你详细讲一下

**答**：文件名是 `protocol_encoder.c`。`protocol_encode(const DeviceStatus *status, size_t *packet_length)` 的任务是把一次设备状态快照编码成可直接发送到 UART 的数据帧，并把**实际发送长度**写入 `*packet_length`。帧格式为：

```text
字节 0：JSON 负载长度的高 8 位
字节 1：JSON 负载长度的低 8 位
字节 2 起：JSON 正文（不包含字符串结尾的 '\0'）
```

例如 JSON 正文长 300 字节，即十六进制 `0x012C`，帧头就是 `01 2C`，完整发送长度为 302 字节。这里的两字节长度头采用**大端序**，只计算 JSON 正文，不包含帧头。

## 具体执行步骤

1. **准备 JSON 模板**。`static const char format[]` 定义字段和 `snprintf` 占位符。相邻的 C 字符串字面量会自动连接，所以虽然模板分多行写，最终仍是一个连续字符串。`%s` 对应设备 ID、固件版本和复位原因名称；`%llu` 对应运行时间；`%.1f` 对应 CPU 负载和温度；`%u` 对应频率、内存和看门狗计数；`%d` 对应 Wi-Fi RSSI。`STATUS_ARGS` 宏把这两次 `snprintf` 都要用的一组参数集中写在一处，其中 `reset_reason_name()` 把复位原因编号映射成可读文本，`wifi.connected` 则变为 JSON 中不带引号的 `true` 或 `false`。
2. **检查参数**。如果 `packet_length == NULL`，函数直接返回 `NULL`，因为无法交还结果长度。否则先令 `*packet_length = 0`；如果 `status == NULL`，也返回 `NULL`。因此除长度指针本身无效的情况外，失败时长度保持为 0。
3. **先计算 JSON 所需长度**。`snprintf(NULL, 0, format, STATUS_ARGS)` 不写入缓冲区，只返回完整 JSON 需要的字符数 `required`，**不计字符串结尾的 `\0`**。由于运行时间等数字的位数会变化，先测长度可以精确分配内存。若格式化失败或长度超过 `UINT16_MAX`（65535，两字节帧头能表示的上限），函数返回 `NULL`。
4. **分配最终数据帧**。`payload_length` 是 JSON 长度；`malloc(payload_length + 3U)` 分配了“2 字节帧头 + JSON 正文 + 1 字节字符串终止符”。这里的 `3U` 是数值 3，和问题 2 中的 `2U` 一样，`U` 只指定无符号类型。内存分配失败则返回 `NULL`。
5. **生成 JSON**。第二次 `snprintf` 从 `packet + MONITOR_HEADER_SIZE`（即 `packet + 2`）开始写，缓冲区大小给 `payload_length + 1U`，其中多出的 1 字节给结尾的 `\0`。写完之后 `#undef STATUS_ARGS` 取消宏定义。如果实际写入的字符数与先前测得的 `required` 不一致，就 `free(packet)` 并返回 `NULL`，避免发送不完整的 JSON。
6. **填帧头并返回**。`payload_length >> 8U` 取长度高 8 位，`payload_length & 0xffU` 取低 8 位，分别写入 `packet[0]` 和 `packet[1]`。最后设置 `*packet_length = payload_length + MONITOR_HEADER_SIZE` 并返回 `packet`。末尾的 `\0` 只供 `snprintf` 使用，**不计入发送长度**。

调用方 `uart_task()` 用 `uart_service_send(packet, packet_length)` 发送整帧，再调用 `free(packet)` 释放内存。这个返回的指针由调用方负责释放，不能只发送 JSON 部分，也不能把末尾的 `\0` 算进帧长。

例如下面的简化示意展示了内存与发送范围的区别：

```text
分配的内存：[长度高位][长度低位][JSON 的 N 个字节][\0]
实际发送：  [长度高位][长度低位][JSON 的 N 个字节]
            ←──────────── packet_length = N + 2 ────────────→
```

需要留意：这是用固定格式模板手工生成 JSON。当前设备 ID、版本号等字符串由固件配置提供；以后若加入用户输入的任意字符串，应处理 JSON 转义。`STATUS_ARGS` 中的显式类型转换则是为了让实参类型与 `snprintf` 的格式符匹配。


# 问题4：加入 LCD 图片首页后，为什么 LCD 周期性闪白、随后黑屏，OLED 信息也会消失再恢复？如何定位和解决？

**答**：这次不是单纯的 LCD 显示问题。板子在启动后反复发生 **panic 重启**：LCD 初始化时会清成白色，图片绘制开始时会清成黑色；整板重启还会使 OLED 暂时熄灭，待初始化和显示任务重新运行后，OLED 信息又出现。因此，两块屏幕的现象实际上来自同一条启动与重启链路。

## 现象与最初排查

烧录加入首页和菜单后的固件时，LCD 大约每隔数秒闪白，然后变黑；OLED 上的信息同时消失，之后又显示。`assets/home.png` 是一张 **320×240、约 50 KB、非隔行扫描的 PNG**。在电脑上检查过它的 PNG 块 CRC 和压缩数据，文件本身有效；生成的 `images.bin` 也包含该图片，分区能够挂载并找到 `0:/home.png`。

最初通过 CH340 所在的 **COM4 / UART0** 读取串口，只能看到 ROM 启动信息和周期性遥测帧。多次出现 `rst:0xc (RTC_SW_CPU_RST)`，遥测中的 `resetReason` 随后变为 `PANIC_RESET`，且每次 `uptime` 都重新从约 6 秒开始。这些证据确认是整板重启，而不是仅仅某个显示任务停止刷新。

但是，工程原本配置了 `CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG=y`，应用日志与 panic 调用栈输出到 **USB-JTAG 控制台**；COM4 的 UART0 主要用于遥测。只看 UART0 时能判断发生了重启，却看不到具体报错。为抓取调用栈，排查期间临时把控制台切到 UART0，重新构建、烧录后读取 COM4；定位完成后又恢复了原来的 USB-JTAG 控制台配置。

## 日志如何指向根因

临时打开 UART0 控制台后的关键输出如下，省略了其他启动日志和二进制遥测帧：

```text
I (...) BLE_SERVER: BLE server initialized
I (...) pic_process: Displaying 0:/home.png
E (...) png_decode: Not enough heap for 320x240 PNG buffer
assert failed: block_next tlsf_block_functions.h:161 (!block_is_last(block))
Rebooting...
```

调用栈经过 `png_decode()` → `pic_process_show_fullscreen()` → `home_display_draw()` → `ui_display_task()`。这说明 FAT 图片分区和图片路径已经工作，故障发生在**开始 PNG 解码之后**。当时遥测报告 `heapFree` 约 **110 KB**、`psramFree` 为 **0**；原 `pngle_new()` 要为 320×240 的 RGB565 图片保存整帧像素，仅像素数据就约为 `320 × 240 × 2 = 153600` 字节，还需要解码器和其他缓冲区。固件虽然运行在带 PSRAM 的板子上，但 `sdkconfig` 中 `CONFIG_SPIRAM` 原先关闭，导致这些分配只能竞争有限的内部堆。

内存分配失败后，旧的 PNG 读取与清理路径还有第二层问题：部分失败分支会无限循环；动态分配的 FatFs `FIL` 文件对象在关闭、释放时触发了堆断言。于是 LCD 已被 `pic_process_show_fullscreen()` 清成黑色，却来不及画出图片，设备随后重启。此前仅仅调整初始化顺序、给分配失败加判断，仍不足以使图片成功显示。

## 修改过程

1. **先调整启动顺序**。`app_main()` 在 BLE、OLED、传感器、UART 和遥测服务初始化完成后才启动 LCD 显示任务。这样首页图片解码不会抢在其他外设初始化之前运行，也便于从日志判断各阶段是否成功。
2. **让 PNG 错误正常退出**。`png_decode()` 现在检查 FatFs 打开、读取、解码和缓冲区分配结果，错误时记录日志、关闭文件并释放资源，不再在错误分支中永久 `while` 循环。`home_display_draw()` 在 PNG 显示失败时可以回退到文字首页。
3. **减少图片内存占用**。原 `pngle_new()` 为每一行保存像素，合起来就是一整帧。现在 PNG 绘制只保留一个 LCD 扫描行，解码回调填满一行后就通过 `pic_phy.multicolor()` 送往 LCD。当前逐行输出适用于**非隔行扫描 PNG**；隔行扫描 PNG 会明确报不支持。JPEG 解码路径没有在这次修改中改成逐行方式。
4. **启用板载 PSRAM**。在 `sdkconfig.defaults` 中启用 `CONFIG_SPIRAM`、八线模式 `CONFIG_SPIRAM_MODE_OCT`、80 MHz 和 `CONFIG_SPIRAM_USE_MALLOC`。诊断日志随后确认识别到 **8 MB PSRAM**，并通过启动时的内存测试。逐行绘制降低了单张图片的缓存需求；PSRAM 则为解码器和系统其他分配提供空间。
5. **修复 FatFs 文件对象生命周期**。启用 PSRAM 后曾看到 `PNG data ended before IEND`，并再次在释放动态 `FIL` 对象时触发堆断言。将该文件对象改为函数内的 `FIL file`，保持 `f_open()` / `f_read()` / `f_close()` 的调用顺序后，PNG 解码完成回调 `png_finish()` 正常触发，不再出现释放断言。这个错误与前面的内存不足叠加，必须分别排查。

这里“图片文件约 50 KB”和“解码需要的内存”不是一回事：前者是压缩后的 Flash 文件大小；后者包括展开后的像素和解码工作区。即使图片分辨率刚好等于 LCD 的 320×240，也可能因解码缓存不足而失败。

## 验证结果

临时 UART0 诊断构建烧录后，日志确认 PSRAM 初始化成功，并出现：

```text
I (...) esp_psram: Found 8MB PSRAM device
I (...) esp_psram: SPI SRAM memory test OK
I (...) pic_process: Displaying 0:/home.png
I (...) png_finish: png_finish
I (...) png_decode: elapsed time[ms]:430
```

接下来几秒的遥测 `uptime` 从约 **7 秒连续增加到 11 秒**，没有新的 `PANIC_RESET`。恢复 USB-JTAG 控制台并烧录最终固件后，再从 COM4 读取约 13 秒，`uptime` 从约 **6 秒持续增长到 12 秒**，只出现一次启动，没有重复重启。最后在开发板上确认 **LCD 首页图片与 OLED 信息均正常显示**。

**以后遇到类似问题**：先看 `uptime` 和 `resetReason` 判断是不是整板重启，再确认应用控制台实际连接在哪个接口；接着按“图片分区挂载 → 找到文件 → 解码内存分配 → 解析完成 → LCD 绘制”的顺序检查日志。不要只根据屏幕颜色推断是 LCD 接线或图片分辨率问题。


# 问题5：新增加的这个home和菜单显示，按键检测整体的运行流程是怎么样的，请详细展开讲讲，尤其是用了哪些api函数，这个函数完成了什么工作。

**答**：`ui_display.c` 使用独立的按键任务和 LCD 显示任务。`home_display.c` 负责画首页，`menu_display.c` 负责画菜单；按键任务负责读取与消抖，显示任务负责页面状态和切换。下面按照当前实现的执行顺序说明。

## 1. 上电后如何出现首页

`app_main()` 先初始化 I2C、XL9555、LCD 等外设以及其他服务，最后调用 `ui_display_start()`。该函数用 `xQueueCreate(16, sizeof(ui_queue_event_t))` 创建显示事件队列，通过 `xTaskCreate()` 分别创建 `ui_key_task` 和 `ui_display_task`，并向 XL9555 驱动注册 GPIO 中断回调。因此，`app_main()` 后面的 LED 循环不会挡住界面运行：界面和按键处理都在各自的 FreeRTOS 任务中执行。

`ui_display_task()` 启动后调用 `pic_process_init("images")`，通过 ESP-IDF 的 `esp_vfs_fat_spiflash_mount_ro()` 把标签为 `images` 的 Flash FAT 分区只读挂载，并初始化图片解码库。随后把当前页面设为 `UI_PAGE_HOME`，调用 `ui_draw_page()`，由它转调 `home_display_draw()`。即使图片分区挂载失败，任务也会继续运行，首页会显示文字提示。

`home_display_draw()` 依次检查 `0:/home.jpg`、`0:/home.jpeg`、`0:/home.png`。`pic_process_exists()` 使用 FatFs 的 `f_stat()` 判断文件是否存在；找到后，`pic_process_show_fullscreen()` 清屏并调用相应的图片解码函数绘制。若都没有可用图片，则用 `lcd_clear()`、`lcd_show_string()` 等 LCD 接口画文字首页。目前这里处理的是静态图片，没有 GIF 播放逻辑。

启动路径可以概括为：

```text
app_main()
  → ui_display_start()：创建队列、按键任务和界面任务，注册按键中断
  → ui_display_task()：挂载 images 分区，设置 HOME 页面
  → ui_draw_page() → home_display_draw()：绘制首页
  → 进入界面任务的循环
```

## 2. 按键是怎样被检测到的

四个按键接在 XL9555 的输入端口上。按键状态改变后，XL9555 通过 `INT#` 输出中断；开发板上用杜邦线把 P5 的 1 脚 `IIC_INT` 接到 P1 的 13 脚 `IO14`，即 ESP32-S3 的 GPIO14。`xl9555_interrupt_register()` 为 GPIO14 注册下降沿中断处理函数 `xl9555_gpio_isr()`；它调用 `ui_key_interrupt_callback()`，通过 `vTaskNotifyGiveFromISR()` 唤醒按键任务。中断回调不执行 I2C 读写。

`ui_key_task` 平时阻塞在 `ulTaskNotifyTake(pdTRUE, portMAX_DELAY)`；收到通知后，才调用 `ui_read_key()` 读取按键。`ui_display_start()` 还会在启动时通知它采样一次，以处理注册中断前就已按住的键。显示任务则阻塞在 `xQueueReceive(ui_queue, &event, portMAX_DELAY)`，不再负责循环扫描按键。

`ui_read_key()` 调用 `xl9555_read_byte(ports, sizeof(ports))` 一次读取 XL9555 的两个输入端口字节。底层通过 I2C 的 `i2c_master_transmit_receive()` 与 XL9555 通信。四个按键位于第二个字节 `ports[1]` 的 P1.7～P1.4：

| 按键 | 检查的位 | 菜单中的作用 |
| --- | --- | --- |
| KEY0 | `0x80`，P1.7 | 返回 |
| KEY1 | `0x40`，P1.6 | 下移 |
| KEY2 | `0x20`，P1.5 | 确认 |
| KEY3 | `0x10`，P1.4 | 上移 |

这些按键为**低电平有效**：相应位为 0 才表示按下。`ui_read_key()` 成功时通过输出参数给出 `KEY0_PRES`～`KEY3_PRES` 之一，没按键则为 0；I2C 读取失败时返回错误码。代码按 KEY0、KEY1、KEY2、KEY3 的顺序检查，因此同时按下多个键时只处理先检查到的那个。此处没有调用驱动里另一个 `xl9555_key_scan()` 函数。

按键任务先读取一次，再通过 `vTaskDelay(pdMS_TO_TICKS(20))` 等待消抖，第二次读到相同的非零键值后，用 `xQueueSendToFront()` 向显示队列投递 `UI_EVENT_KEY`。显示任务收到后调用一次 `ui_handle_key()`。按键任务随后持续检查松开状态；按住不放不会连续投递事件，连续两次读到无按键后才等待下一次中断。

## 3. 页面如何切换

显示任务收到 `UI_EVENT_KEY` 后调用 `BEEP_ONE_SHOT`，再由 `ui_handle_key()` 根据当前的 `ui_page_t` 页面和键值修改页面或菜单选中项，调用 `ui_draw_page()` 绘制。当前规则如下：

| 当前页面 | 按键 | 结果 |
| --- | --- | --- |
| 首页 `HOME` | 任意 KEY0～KEY3 | 进入菜单 |
| 菜单 `MENU` | KEY3 / KEY1 | 选中项循环上移 / 下移 |
| 菜单 `MENU` | KEY2 | 打开选中项：红外/BLE 页、ALS/PS 页，或返回首页 |
| 菜单 `MENU` | KEY0 | 返回首页 |
| 红外/BLE 页或 ALS/PS 页 | KEY0 | 返回菜单 |

在红外/BLE 页和 ALS/PS 页按其他三个键，目前没有操作。菜单选中项会保留，因此从子页面返回菜单时仍选中原来的那一项。`ui_draw_page()` 只是分发绘制：`HOME` 调用 `home_display_draw()`，`MENU` 调用 `menu_display_draw()`，另两个页面调用各自的绘制函数。ALS/PS 页现已接入 AP3216C 数据，并在数值变化时更新对应区域。

`menu_display_draw()` 用 `lcd_clear()` 清屏，使用 `lcd_fill()` 画分隔线和选中项左侧标记、`lcd_draw_rectangle()` 画选中项边框，并用 `lcd_show_string()` 写标题、选项及按键提示。它只负责画面，不读取按键，也不决定跳转。按下菜单键后会重新绘制菜单以更新高亮位置。

## 4. 红外和蓝牙数据与按键有什么关系

BLE 回调通过 `ui_post()` 发送连接、写入和通知状态事件；`ui_post()` 也支持 `UI_EVENT_IR`，但目前工程中还没有发送这种红外事件的调用点，因此红外区域暂时不会随红外数据更新。`ui_post()` 把事件需要的数据复制到 `ui_queue_event_t` 中，再通过 `xQueueSend(..., 0)` 非阻塞地送入显示队列。`ui_display_task()` 的 `xQueueReceive()` 收到事件后，`ui_store_event()` 保存最新数据。如果当前正处于红外/BLE 页，就调用 `ui_draw_receiver_event()` 更新相应区域；如果在首页或菜单，数据仍会保存，等进入红外/BLE 页时再由完整绘制函数显示。队列满时本次事件会丢弃并写日志。

**显示事件队列也传送按键事件**。按键任务负责 I2C 读取与消抖，再把键值投递到队列；图片绘制、菜单重绘和接收数据更新仍由同一个显示任务执行，避免多个任务同时调用 LCD 绘图接口。OLED 信息则由自己的显示任务处理，与这里的 LCD 页面状态独立。

例如，开机显示 `home.png` 后按 KEY1：按键任务读到稳定的 KEY1，首页切换到菜单；再按 KEY1，选中项从“红外/BLE”移到“ALS/PS”；按 KEY2 进入传感器数据页；按 KEY0 回到菜单；再按 KEY0 回到首页。

# 问题6：改用 XL9555 中断检测按键后，首页正常显示但按键无反应，如何定位并解决？

**答**：故障由**软件中断引脚定义与开发板实际连线不一致**引起。最初把 `XL9555_INT_IO` 定义为 GPIO40，但 GPIO40 同时是 LCD 的控制引脚 `LCD_NUM_WR`。初始化 LCD 后，GPIO40 被配置为输出，无法作为此处 XL9555 `INT#` 的独立输入。查看原理图后，改用杜邦线把 XL9555 中断信号接到空闲的 GPIO14，并更新引脚定义；用户重新烧录后确认按键工作。

## 现象与调试边界

固件启动后，LCD 首页图片能显示、LED 持续闪烁、OLED 时间持续变化，但短按 KEY0～KEY3 不会进入菜单。屏幕与其他任务仍运行，说明不能仅凭“按键没反应”判断整个程序卡死。当前按键路径是：

```text
XL9555 P1.4～P1.7 按键输入 → XL9555 INT# → ESP32-S3 GPIO 中断
  → xl9555_gpio_isr() → ui_key_interrupt_callback()
  → vTaskNotifyGiveFromISR() → ui_key_task 醒来并经 I2C 读取、消抖
  → xQueueSendToFront(UI_EVENT_KEY) → ui_display_task → ui_handle_key()
```

调试时不要一开始就改页面绘图函数。沿这条路径由后往前设置断点，找到第一个没有执行的环节。

## 实际排查经过

1. **确认程序在运行**。JTAG 连接后，GDB 自动在 `app_main()` 设置过临时断点。执行 `>continue` 后首页、LED、OLED 正常，证明启动流程至少已经运行到各自任务。暂停时落在 `cpu.c` 的 `esp_cpu_wait_for_intr()`，线程为 `IDLE0`；这是空闲任务等待中断，不能据此判断卡死。
2. **检查断点本身**。曾在 UI 首页绘制位置反复看到 `SIGTRAP`，单步时 OpenOCD 输出 `Stepping doesn't seem to change PC!`；另一次看到 `Cannot insert breakpoint ... 0x4200fa6d`。清空断点并重新调试后，`>info break` 用来核对实际生效的断点；`>x/i 0x4200fa6d` 显示该地址是 `app_main` 中调用 `ui_display_start()` 的指令。GDB 控制台输入原生命令要带 `>`，否则调试界面可能将其当成表达式求值。上述断点或单步提示本身不足以证明按键故障发生在该行。
3. **先检查 UI 回调是否执行**。用 `>hbreak ui_key_interrupt_callback` 设置硬件断点，`>info break` 确认断点存在，再 `>continue` 并按键。按键后没有命中回调，说明应继续往中断链路的上游查，而不是先改 `ui_handle_key()` 或菜单逻辑。
4. **区分注册失败和中断未到达**。暂停后，`>p xl9555_interrupt_registered` 得到 `true`，`>p/x xl9555_interrupt_callback` 得到非零地址 `0x40377af8`。这说明注册状态和回调指针正常，但不证明芯片管脚收到了中断。用 `>hbreak xl9555_gpio_isr` 在驱动中断入口设置硬件断点，继续运行并反复按键，仍没有命中。此次 `>info break` 只显示驱动 ISR 断点，原 UI 回调断点已不在列表中，因此判断依据是 ISR 断点没有触发。
5. **检查 GPIO40 当前电平与方向**。暂停时通过寄存器读数，避免在 GDB 暂停状态调用 I2C 函数：

   ```gdb
   >p/x ((*(volatile unsigned int *)0x60004040 >> 8) & 1)
   >p/x ((*(volatile unsigned int *)0x6000402c >> 8) & 1)
   ```
  > 这是在 VS Code Debug Console 中执行的 GDB 表达式，不是写进固件的 C 代码。前面的 > 告诉 Debug Console 把后面的内容交给 GDB；p/x 表示“计算表达式并以十六进制显示”。
  > 从里到外看：

    + 0x60004040 是 ESP32-S3 的 GPIO_IN1_REG 地址。ESP-IDF 中定义 GPIO 寄存器基址为 0x60004000，GPIO_IN1_REG 的偏移是 0x40。
    + (volatile unsigned int *) 把这个地址当作指向 32 位硬件寄存器的指针；前面的 * 读取该寄存器。
    + GPIO_IN1_REG 保存 GPIO32 及以上各引脚的输入状态。GPIO40 对应第 40 − 32 = 8 位，因此 >> 8 把它移到最低位。
    + & 1 只留下这一位，结果 0 表示读到低电平，1 表示读到高电平。

    + 0x6000402c 是 ESP32-S3 的 GPIO_ENABLE1_REG 地址，用来查看 GPIO32 及以上引脚的输出使能位
    + GPIO40 对应第 40 − 32 = 8 位，所以右移 8 位，再用 & 1 取出这一位

   ESP32-S3 的 `GPIO_IN1_REG` 位 8 对应 GPIO40 输入电平；`GPIO_ENABLE1_REG` 位 8 对应 GPIO40 输出使能。松开与按住按键时，第一项当时都读到 `0x0`；第二项读到 `0x1`，确认 GPIO40 已作为输出。单次电平读数只是瞬时状态，不能单独证明 XL9555 中断线的接法；方向位和源码、原理图互相印证后，才确定引脚冲突。
6. **对照初始化顺序与原理图**。原代码的 `xl9555.h` 把 `XL9555_INT_IO` 设成 `GPIO_NUM_40`；`lcd.h` 也把 `LCD_NUM_WR` 设成 `GPIO_NUM_40`。`app_main()` 先调用 `xl9555_init()`，再调用 `lcd_init()`；后者用 `gpio_config()` 把 GPIO40 配为输出。随后 `ui_display_start()` 虽然调用 `gpio_set_intr_type()`、`gpio_isr_handler_add()`、`gpio_intr_enable()` 注册中断，但没有把 GPIO40 变回独立输入，且不能把 LCD 正在使用的脚同时当作 XL9555 INT。原理图进一步显示：XL9555 的 `INT#` 经 `IIC_INT` 引到 P5 的 **1 脚**；P5 的 2 脚是 `SPI_MISO`，可通过 1–2 跳帽连接，但本项目要保留 SPI_MISO。P5 是排针编号，不是 ESP32 的 GPIO5。

## 修复与验证

选择独立的中断输入：用杜邦线连接 **P5 1 脚（`IIC_INT`）→ P1 13 脚（`IO14` / ESP32-S3 GPIO14）**，P5 的 1–2 脚不短接，保留 GPIO13 的 SPI_MISO 功能。把 `XL9555_INT_IO` 改为 `GPIO_NUM_14`，GPIO40 继续供 LCD 使用；SPI 配置无需修改。P1 的“13 脚”是排针位置，不是 GPIO13。用户完成接线并重新烧录后，确认按键已经正常工作。此验证证明新引脚和接线能触发应用中的按键处理；文中先前的 GDB 输出来自修复前的固件。

## 以后遇到类似故障的排查顺序

1. **先确认故障范围**：看其他显示、LED、时间和日志是否持续运行，区分整板重启、任务阻塞和单一路输入失效。手动暂停后落在 `IDLE0` 通常只表示当时 CPU 空闲。
2. **画出完整信号链**：从实体按键、扩展芯片输入、INT 线路、ESP GPIO、ISR、任务通知、I2C 读取、队列事件直到界面处理，逐段定位，不把“按键不响应”直接归咎于绘图。
3. **断点从应用层向硬件层移动**：先在 UI 回调，再在驱动 ISR 设置硬件断点；每次用 `>info break` 确认实际断点，用 `>continue` 运行后操作按键。若 ISR 命中而 UI 不处理，再查任务通知、按键原始值、消抖和队列；若 ISR 不命中，优先查 GPIO 与连线。
4. **注册成功不等于信号到达**：分别检查回调指针、GPIO 中断配置、输入电平和方向。读 ESP32-S3 GPIO 寄存器时要按 GPIO 编号换算位号，并对照该芯片的寄存器定义；不要把某一次瞬时电平直接当成最终结论。
5. **对照完整原理图和引脚占用**：检查引脚是否经跳帽或排针才连接，P1/P5 是连接器编号；核对所有 `GPIO_NUM_*` 定义及初始化先后，特别留意一个 GPIO 被两个驱动配置。保留 SPI_MISO 时，不要把 `IIC_INT` 跳接到 SPI_MISO；选择真正空闲且已物理连接的 GPIO。
6. **修复后做功能验证**：重新构建、烧录，观察首页、OLED 和 LED 是否照常工作；逐个短按四键、检查菜单进入、上下移动、确认、返回，再长按验证不会重复触发。若仍异常，再沿 ISR → 按键任务 → UI 队列逐级调试。


# 问题7：现在互斥锁和队列发送分别是怎么工作的，详细的流程是？互斥锁如何防止撞车？

**答**：现在有两条发送路径，但最终都经过 `uart_service_send()`。队列负责让发送任务依次处理待发帧；互斥锁负责保证多个任务调用 UART 写入时，一次只允许一个任务写完整帧。两者解决的问题不同，因此在当前实现中同时存在。

## 1. 先认识一帧和两个任务

发往 Qt 的数据格式仍是“**两字节大端序的 JSON 长度 + UTF-8 JSON 负载**”。`protocol_encode()` 编码状态帧；`protocol_encode_log()` 编码手动指定的日志帧，并完成 JSON 特殊字符转义。两者返回由 `malloc()` 分配的完整帧，最终都需要 `free()`。

`monitor_task` 默认每隔 `MONITOR_REPORT_INTERVAL_MS`（当前为 1000 ms）采集一次设备状态，编码后投递到 `tx_queue`。`uart_task` 是该队列唯一的消费者，专门取帧并发送。另一个 `command_task` 负责从 UART 接收 Qt 命令；UART 的收、发方向彼此独立，它不消费发送队列。

## 2. 队列发送如何运行

以 BLE 菜单命令成功时调用 `telemetry_log_send(..., TELEMETRY_LOG_QUEUED)` 为例：

```text
BLE 回调所在任务
  → telemetry_log_send()
  → protocol_encode_log() 分配并生成完整帧
  → enqueue_frame() 创建 {data 指针, length} 描述项
  → xQueueSend(tx_queue, &frame, 0)
  → 立即返回；此时帧可能尚未发出

uart_task
  → xQueueReceive(tx_queue, &frame, portMAX_DELAY) 等待并取出一项
  → uart_service_send(frame.data, frame.length)
  → free(frame.data)
```

`telemetry_service_init()` 用 `xQueueCreate(8, sizeof(tx_frame_t))` 创建容量为 8 项的队列。**队列复制的是描述项里的指针和长度，不是指针指向的整帧字节。**投递成功后，帧缓冲区的所有权交给 `uart_task`，调用方不能再修改或释放它；发送任务写完后释放。若 `xQueueSend(..., 0)` 遇到队列已满，它不会等待，`telemetry_log_send()` 会释放刚编码的帧并返回 `false`。状态帧也使用同一个队列，队列满时本次状态快照会被丢弃。

这里的 `xQueueReceive(..., portMAX_DELAY)` 使发送任务在队列为空时休眠；有新帧时 FreeRTOS 唤醒它。排队模式的 `true` 只表示**成功入队**，不表示 UART 已写完，更不表示 Qt 已收到。

## 3. 互斥锁直发如何运行

以 Qt 校时成功后调用 `telemetry_log_send(..., TELEMETRY_LOG_DIRECT)` 为例：

```text
command_task
  → telemetry_log_send()
  → protocol_encode_log() 分配并生成完整帧
  → uart_service_send(packet, length)
      → xSemaphoreTake(uart_tx_mutex, portMAX_DELAY) 取得锁
      → uart_write_bytes(UART0, packet, length) 写入整帧
      → xSemaphoreGive(uart_tx_mutex) 释放锁
  → free(packet)
  → 返回写入结果
```

`uart_service_init()` 安装 UART 驱动后，用 `xSemaphoreCreateMutex()` 创建 `uart_tx_mutex`。直发时，**调用 `telemetry_log_send()` 的任务自己承担等待和 UART 写入的时间**；它不会把帧交给 `uart_task`。`portMAX_DELAY` 表示等待锁可用，不是 UART 发送完成的超时时间。当前代码创建 UART 驱动时发送缓冲区大小为 0，`uart_write_bytes()` 可能阻塞调用任务直至写入完成，因此不应在中断服务函数里使用直发。

## 4. 锁怎样防止“撞车”

假设 `uart_task` 要发送状态帧 A，同时 `command_task` 要直发日志帧 B。若两个任务各自分几次调用底层写入而没有统一保护，字节流可能变成 `A 的帧头 → B 的帧头和负载 → A 的负载`，Qt 按帧头长度解析就会得到错帧。

当前两条路径都调用同一个 `uart_service_send()`，锁覆盖**一次完整的 `uart_write_bytes(data, length)` 调用**。先取得锁的任务写完该帧并释放锁，另一任务才能进入写入区域。因此 UART 上出现的顺序只会是 `完整 A → 完整 B` 或 `完整 B → 完整 A`，不会由这两条路径交叉拼接。锁不是锁住整个 UART 的收发：`command_task` 仍可读取 Qt 发来的字节。

互斥锁保证的是**互不交叉**，不保证直发日志一定排在已入队状态帧之后。直发任务和 `uart_task` 谁先拿到锁，谁就先写；队列内部的帧则由 `uart_task` 按出队顺序处理。因此不要依赖“先入队就一定先于随后直发”的全局顺序。此保证也只覆盖调用 `uart_service_send()` 的发送方；若以后新增代码直接调用 `uart_write_bytes()` 写同一个 UART0，应改为走这个接口。

## 5. 怎样选择，以及 `ESP_LOG*` 的关系

在希望调用方尽快继续执行的 BLE 回调等位置，用 `TELEMETRY_LOG_QUEUED`；在明确可以等待 UART 的任务里，为学习或少量即时发送使用 `TELEMETRY_LOG_DIRECT`。两种模式都只能在任务上下文使用。队列可以在满时丢帧；直发没有这层排队，但可能等待互斥锁和 UART 写入。`uart_service_send()` 返回 `true` 表示本次完整帧交给 UART 写入接口，并不是 PC 已确认收到。

这些日志帧只来自显式调用 `telemetry_log_send()` 的地方。`ESP_LOGI/W/E` 仍按 ESP-IDF 的控制台配置输出，不会自动进入 `tx_queue`，也不会自动变成发给 Qt 的日志帧。


# 问题8：CPU0、CPU1 的负载具体怎么计算？

**答**：这里的“CPU 负载”定义为**某个采样时间段内，该核心没有运行 FreeRTOS 空闲任务的时间比例**。它不是 CPU 主频，也不是把两个核心的所有任务运行时间相加后求出的一个总百分比。每个核心单独计算，结果分别写入 `core0Load`、`core1Load`。

## 采样的数据与公式

启用 `CONFIG_FREERTOS_GENERATE_RUN_TIME_STATS` 后，FreeRTOS 记录任务累计运行时间。当前配置用 ESP Timer 作统计时钟，单位为微秒，并将运行时间计数器设为 64 位。`system_monitor.c` 对每个核心读取两项数据：

1. `ulTaskGetIdleRunTimeCounterForCore(core)`：该核心空闲任务自启动以来累计运行的时间，记作 `idle`。
2. `esp_timer_get_time()`：本次采样时的单调时间，记作 `time`。

保存上一次的 `(idle_prev, time_prev)`，下次采样后分别求差：

```text
采样间隔 Δt       = time_now − time_prev
空闲时间 Δidle     = idle_now − idle_prev
该核心负载百分比  = (1 − Δidle / Δt) × 100%
```

例如 CPU0 两次采样相隔 `1,000,000 µs`，其空闲任务累计运行时间增加 `750,000 µs`，则这段时间约有 75% 在运行空闲任务，CPU0 负载约为 **25%**。CPU1 使用自己的空闲时间差和采样间隔独立计算；两核各有 100% 的时间基准，不能用两个核心合计的 2 秒作单核分母。实际读数受调度和采样开销影响，代码把超过 100% 的空闲比例截到 100%，使显示负载保持在 0～100%。

## 当前代码的实际执行顺序

`system_monitor_collect()` 会被遥测任务和 OLED 任务调用，因此监控模块用 `cpu_sample_mutex` 保护“上次采样”及“上次负载”，避免两任务同时更新。`read_cpu_status()` 对 CPU0、CPU1 分别调用 `esp_ipc_call_blocking()`：目标核心的 IPC 任务开始执行时，正在运行的空闲任务会切出，其运行时间先结算；短回调再读取该核心的空闲计数和 `esp_timer_get_time()`。这样即使某个核心长期空闲，也不会因为其空闲任务一直未切出而读到过时的累计值。

第一次读取只有一个时间点，无法计算时间差，所以只保存基线，负载暂为 `0.0`。如果距上次有效采样不足 `250 ms`，则返回上次负载；达到间隔后才更新。启用 64 位运行时间计数器可避免累计任务时间较早回绕；这里每次用相邻样本求差，也不会拿“自开机以来的空闲百分比”当作当前负载。Qt 收到的 `cpu.core0`、`cpu.core1` 数值就是这两个百分比，原有 JSON 字段无需调整。

## 如何理解读数

当某核心多数时间运行空闲任务时，负载接近 0%；当它持续运行其他任务时，负载接近 100%。采样值反映的是**最近一次有效采样窗口**，不代表某一瞬间的状态。FreeRTOS 的任务运行时间统计有开销，而且空闲时间法会受中断、同为空闲优先级的其他任务、节能休眠等因素影响；因此它适合观察趋势，不能当作硬件级精密测量。`frequencyMHz` 是另一个独立字段：240 MHz 的工作频率并不意味着 100% 负载。

当前工程的 `sdkconfig.defaults` 保存上述 FreeRTOS 配置；构建时生成的 `sdkconfig` 也启用了它们。改动后应在开发板上观察空闲时两核负载，并用一个短时间的计算任务验证对应核心的读数升高，才能确认实际数值表现。


# 问题9：SerialManager具体承担了什么工作？有哪些重要的api？开发板是怎么与上位机连接的？或者说上位机是怎么识别到开发板的？

**答**：`SerialManager` 是 Qt 上位机的**串口传输层**：列出电脑上的串口、打开或关闭用户选定的端口、收发原始字节，并通过信号报告数据和错误。它不知道 JSON 字段的含义，也不负责判断收到的设备是不是 ESP32-S3。当前程序把“找到一个 COM 口”“成功打开 COM 口”和“收到本项目的设备状态帧”分成了三个步骤。

## 1. 开发板与上位机之间的物理路径

当前开发板的 USB-C 接口连接板载 CH340 USB 转串口芯片。电脑把 CH340 识别为一个串口设备并分配端口名，例如 `COM4`；CH340 再把 USB 数据与 ESP32-S3 的 UART 电平信号互相转换。固件的 `uart_service_init()` 使用 **UART0、GPIO43(TX)、GPIO44(RX)、115200 波特率、8 数据位、无校验、1 停止位、无硬件流控**。Qt 打开相同的 COM 口并使用匹配的串口参数，双方才能交换字节。`COM4` 是电脑当前分配的端口名，不是 ESP32 固件里写死的编号，也可能在换 USB 口或驱动后变化。

```text
ESP32-S3 UART0 (GPIO43 TX / GPIO44 RX)
  ↔ 开发板上的 CH340 ↔ USB-C 数据线 ↔ Windows 串口驱动 (COMx)
  ↔ SerialManager ↔ ProtocolParser ↔ DeviceSession / DeviceManager ↔ Qt 界面
```

这里的“识别”首先由操作系统和 CH340 驱动完成：它们让串口出现在系统中。**当前 Qt 程序没有按 USB VID/PID、芯片型号或序列号自动筛选开发板**，也没有扫描每个 COM 口发送探测命令。`MainWindow::refreshPorts()` 只是调用 `SerialManager::availablePorts()` 列出可用端口，用户自己选择并点击“连接”。当前构建已安装 Qt SerialPort，`MONITOR_HAS_QSERIALPORT=1`，因此列表来自 `QSerialPortInfo::availablePorts()`。若在未安装该模块的 Windows 环境重新配置并构建，备用分支会用 `QueryDosDeviceW()` 枚举 `COM1`～`COM256`。两种方式列出的都可能是别的串口设备。

## 2. SerialManager 的主要接口

| 接口或信号 | 当前作用 |
| --- | --- |
| `availablePorts()` | 返回系统可用的串口名称，供界面“刷新串口”使用。 |
| `open(portName, baudRate)` | 打开指定串口并配置 8N1、无流控；成功后发出 `connected()`，失败时发出 `errorOccurred()`。 |
| `close()`、`isOpen()` | 关闭端口并发出 `disconnected()`；查询端口是否已打开。 |
| `send(data)` | 将已编码的字节写入串口；返回值只表示本次写入调用的结果，不是开发板已处理命令的确认。 |
| `dataReceived(data)` | 串口收到字节时发出。一次信号携带的字节数不保证恰好是一帧。 |

`SerialManager.h` 声明类和成员，`SerialManager.cpp` 实现上述操作。当前构建使用 Qt SerialPort 后端；缺少该模块的 Windows 环境仍可使用系统串口 API 备用分支。两者对 `DeviceManager` 提供相同的接口。

## 3. 从“串口已连接”到“设备已识别”的软件流程

1. 用户在界面选择 `COMx` 和 `115200`，点击“连接”。`MainWindow::toggleConnection()` 调用 `DeviceManager::connectPort()`，后者调用 `SerialManager::open()`。打开成功只说明电脑占用了这个端口；此时界面提示“串口已连接，等待设备状态”，**尚不能证明连接的是本项目开发板**。
2. ESP32 固件的 `monitor_task` 周期性采集状态，`protocol_encode()` 生成“**2 字节大端 JSON 长度 + JSON 正文**”的数据帧，`uart_task` 经 UART0 发出。Qt 的 `SerialManager` 收到原始字节后发出 `dataReceived`；`ProtocolParser::appendData()` 缓存字节、处理半包或粘包，并在取出完整负载后发出 `packetReceived`。
3. `DeviceSession::onPacketReceived()` 解析 JSON。只有 `type` 为 `status` 的帧才会把 `status_.online` 设为 `true`，读取 `device`、`firmware` 等字段并更新界面。当前固件在 `app_config.h` 中把 `MONITOR_DEVICE_ID` 定为 **`ESP32S3-001`**；这只是协议中的软件标识，不是 CH340 的硬件序列号，也不是自动发现机制。Qt 当前只是读取并显示该字段，**没有校验它必须等于某个指定 ID**；多个开发板若使用同一固件配置，也可能上报相同标识。
4. `DeviceManager` 在收到协议包后重置离线计时器；端口断开或约 3.5 秒内没有新的协议包时，设备会被标为离线。首次收到完整帧后，它还会发送 `set_time` 命令校准开发板系统时间。“串口端口已打开”和“设备在线”因而是两个不同状态。

反向命令也走同一端口：Qt 的 `DeviceManager::requestStatus()` 把 `get_status` JSON 经 `ProtocolParser::frame()` 加上长度帧头，再调用 `SerialManager::send()`；固件的 `command_task` 从 UART0 逐字节收取、解码并通知监控任务立即上报。`SerialManager` 只搬运字节，协议编码、解析、设备状态管理分别由其他模块负责。

**实际使用时**，同一 `COMx` 通常只能被一个程序独占打开。如果 `idf.py monitor` 正占用 CH340 对应端口，Qt 上位机打开该端口就会失败；先关闭 monitor，再在 Qt 中连接。若希望将来自动确认“这个 COM 口确实是目标开发板”，需要在现有协议之上增加设备发现或握手机制，而不能仅凭端口名判断。
