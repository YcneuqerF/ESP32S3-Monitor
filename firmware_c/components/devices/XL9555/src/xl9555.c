#include "xl9555.h"
#include "esp_system.h"


i2c_obj_t xl9555_i2c_master;
static i2c_master_dev_handle_t xl9555_dev_handle;
static xl9555_interrupt_callback_t xl9555_interrupt_callback;
static void *xl9555_interrupt_arg;
static bool xl9555_interrupt_registered;
#define XL9555_I2C_TIMEOUT_MS 400 /* 原寄存器地址 + 两字节数据的超时为 400 ms */
static uint16_t xl9555_failed = 0;

/** @brief Forward the shared XL9555 interrupt to its registered listener.
 * @param arg unused GPIO ISR argument.
 * @retval no return value.
 * @note 中断处理函数需要声明为IRAM_ATTR，以确保其运行在内存中的可执行区域
 */
static void IRAM_ATTR xl9555_gpio_isr(void *arg)
{
    (void)arg;
    if (xl9555_interrupt_callback != NULL) {
        xl9555_interrupt_callback(xl9555_interrupt_arg);
    }
}

/** @brief Register an ISR-safe listener for the shared XL9555 INT pin.
 * @param callback callback invoked from GPIO interrupt context.
 * @param arg caller context forwarded to the callback.
 * @retval ESP_OK on success; an ESP_ERR_* code on invalid state or GPIO failure.
 */
esp_err_t xl9555_interrupt_register(xl9555_interrupt_callback_t callback, void *arg)
{
    if (callback == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (xl9555_dev_handle == NULL || xl9555_interrupt_registered) {
        return ESP_ERR_INVALID_STATE;
    }
    esp_err_t err = gpio_intr_disable(XL9555_INT_IO);
    if (err != ESP_OK) {
        return err;
    }
    err = gpio_set_intr_type(XL9555_INT_IO, GPIO_INTR_NEGEDGE);
    if (err != ESP_OK) {
        return err;
    }
    err = gpio_install_isr_service(0);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        return err;
    }
    xl9555_interrupt_callback = callback;
    xl9555_interrupt_arg = arg;
    err = gpio_isr_handler_add(XL9555_INT_IO, xl9555_gpio_isr, NULL);
    if (err != ESP_OK) {
        xl9555_interrupt_callback = NULL;
        xl9555_interrupt_arg = NULL;
        return err;
    }
    err = gpio_intr_enable(XL9555_INT_IO);
    if (err != ESP_OK) {
        gpio_isr_handler_remove(XL9555_INT_IO);
        xl9555_interrupt_callback = NULL;
        xl9555_interrupt_arg = NULL;
        return err;
    }
    xl9555_interrupt_registered = true;
    return ESP_OK;
}

/** @brief Stop forwarding the shared XL9555 interrupt.
 * @retval ESP_OK if disabled; otherwise a GPIO error.
 */
esp_err_t xl9555_interrupt_unregister(void)
{
    if (!xl9555_interrupt_registered) {
        return ESP_OK;
    }
    esp_err_t err = gpio_intr_disable(XL9555_INT_IO);
    if (err != ESP_OK) {
        return err;
    }
    err = gpio_isr_handler_remove(XL9555_INT_IO);
    if (err == ESP_OK) {
        xl9555_interrupt_registered = false;
        xl9555_interrupt_callback = NULL;
        xl9555_interrupt_arg = NULL;
    }
    return err;
}


/**
 * @brief Read consecutive XL9555 input-port bytes over I2C.
 * @param data destination for consecutive input-port bytes.
 * @param len buffer length in bytes.
 * @retval ESP_OK on success; an ESP_ERR_* code on failure.
 */
esp_err_t xl9555_read_byte(uint8_t *data, size_t len)
{

    if (data == NULL || len == 0)
    {
        return ESP_ERR_INVALID_ARG;
    }
    if (xl9555_dev_handle == NULL)
    {
        return ESP_ERR_INVALID_STATE;
    }
    uint8_t reg = XL9555_INPUT_PORT0_REG;
    /* 写寄存器地址后重复 START，再读取数据；驱动自动处理 ACK/NACK 和 STOP。 */
    return i2c_master_transmit_receive(xl9555_dev_handle, &reg, 1,
                                       data, len, XL9555_I2C_TIMEOUT_MS);
    // 这里虽然是 XL9555_INPUT_PORT0_REG 寄存器开始，但是如果len = 2，就能继续读到高8位的电平情况
    /*
    当 len = 2 时，驱动先接收一个字节并回复 ACK，再接收最后一个字节并回复 NACK。
    驱动并不知道“这个器件有 P0 和 P1”，也不会执行 reg++ 或再发送一次 0x01 来选择 P1。
    它只是继续接收，XL9555 则按自己的规则提供第二个端口的数据
    */
}

/**
 * @brief 向 XL9555 指定寄存器连续写入数据。
 * @param reg [in] 寄存器地址。
 * @param data [in] 待写入的数据。
 * @param len [in] 数据长度，单位字节。
 * @retval ESP_OK 写入成功；其他错误码表示参数、状态或 I²C 错误。
 */
static esp_err_t xl9555_write_byte(uint8_t reg, uint8_t *data, size_t len)
{

    if (data == NULL || len == 0)
    {
        return ESP_ERR_INVALID_ARG;
    }
    if (xl9555_dev_handle == NULL)
    {
        return ESP_ERR_INVALID_STATE;
    }
    /* 连续发送设备地址、寄存器地址和数据，中间不插入 STOP。 */
    i2c_master_transmit_multi_buffer_info_t bufs[2] = {
        {.write_buffer = &reg, .buffer_size = 1},
        {.write_buffer = data, .buffer_size = len},
    };
    return i2c_master_multi_buffer_transmit(xl9555_dev_handle, bufs, 2,
                                           XL9555_I2C_TIMEOUT_MS);
}


/**
 * @brief Update a selected XL9555 output pin.
 * @param pin XL9555 pin mask.
 * @param val output level, zero or one.
 * @retval updated 16-bit output-port value.
 */
uint16_t xl9555_pin_write(uint16_t pin, int val)
{
    uint8_t w_data[2] = {0};
    uint16_t temp = 0x0000;

    ESP_ERROR_CHECK(xl9555_read_byte(w_data, 2)); // 读取16个IO的电平情况

    if (pin <= GBC_KEY_IO) // 如果是低8位
    {
        if (val) // val == 1
        {
            w_data[0] |= (uint8_t)(0xFF & pin);
        }
        else
        {
            w_data[0] &= ~(uint8_t)(0xFF & pin);
        }
    }
    else
    {
        if (val)
        {
            w_data[1] |= (uint8_t)(0xFF & (pin >> 8));
        }
        else
        {
            w_data[1] &= ~(uint8_t)(0xFF & (pin >> 8));
        }
    }

    temp = ((uint16_t)w_data[1] << 8) | w_data[0]; 

    xl9555_write_byte(XL9555_OUTPUT_PORT0_REG, w_data, 2);

    return temp;
}


/**
 * @brief Read the logic level of a selected XL9555 pin.
 * @param pin XL9555 pin mask.
 * @retval 1 for high, 0 for low.
 */
int xl9555_pin_read(uint16_t pin)
{
    uint16_t ret;
    uint8_t r_data[2];

    ESP_ERROR_CHECK(xl9555_read_byte(r_data, 2));
    // 左移8位，左边这个数变成16位了，再做或运算 这里实际上是把读取的高八位和低八位拼接起来了
    ret = r_data[1] << 8 | r_data[0];
    // ret此时代表了XL9555的16个IO口的电平状态，与用户传入的pin口做与运算就能知道pin口的电平状态了
    return (ret & pin) ? 1 : 0;
}

/**
 * @brief 配置 XL9555 的 16 个 IO 方向。
 * @param config_value [in] 方向位图；1 表示输入，0 表示输出。
 * @retval 配置的 16 位方向值。
 */
static uint16_t xl9555_ioconfig(uint16_t config_value)
{
    /* 从机地址 + CMD + data1(P0) + data2(P1) */
    /* P00、P01、P14、P15、P16、P17为输入，其他引脚为输出 -->1111 0000 0000 0011 注意：0为输出，1为输入*/
    uint8_t data[2];
    esp_err_t err;
    int retry = 3;

    data[0] = (uint8_t)(0xFF & config_value); // 取低8位
    data[1] = (uint8_t)(0xFF & (config_value >> 8)); // 取高8位

    do
    {
        
        err = xl9555_write_byte(XL9555_CONFIG_PORT0_REG, data, 2);
        
        if (err != ESP_OK) // 写入失败的重试逻辑
        {
            retry--;
            vTaskDelay(100); 
            ESP_LOGE("IIC", "%s configure %X failed, ret: %d", __func__, config_value, err);
            xl9555_failed = 1;
            
            if ((retry <= 0) && xl9555_failed)
            {
                // 重启esp
                vTaskDelay(5000); 
                esp_restart();
            }
        }
        else
        {
            xl9555_failed = 0;
            break;
        }
        
    } while (retry);
    
    return config_value;
}

/**
 * @brief Configure the XL9555 device on the shared I2C bus.
 * @param self shared I2C bus object.
 * @retval no return value.
 */
void xl9555_init(i2c_obj_t self)
{
    uint8_t r_data[2];

    /* 新驱动必须保存初始化返回的总线句柄。 */
    if (self.init_flag != ESP_OK || self.bus_handle == NULL)
    {
        self = iic_init(I2C_NUM_0);
    }
    if (xl9555_dev_handle != NULL) // 清除前一个设置
    {
        ESP_ERROR_CHECK(i2c_master_bus_rm_device(xl9555_dev_handle));
        xl9555_dev_handle = NULL;
    }
    xl9555_i2c_master = self;
    i2c_device_config_t dev_config = {0};
    dev_config.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    dev_config.device_address = XL9555_ADDR; /* 原始 7 位地址 0x20，不需要左移 */
    dev_config.scl_speed_hz = IIC_FREQ;

    // 拿到XL9555的句柄xl9555_dev_handle，后续读写传入该句柄，驱动就知道使用哪条总线、哪个地址和哪种速率
    ESP_ERROR_CHECK(i2c_master_bus_add_device(self.bus_handle, &dev_config,
                                            &xl9555_dev_handle)); 

    gpio_config_t gpio_init_struct = {0};
    gpio_init_struct.intr_type = GPIO_INTR_DISABLE;
    gpio_init_struct.mode = GPIO_MODE_INPUT;
    gpio_init_struct.pin_bit_mask = (1ull << XL9555_INT_IO);
    gpio_init_struct.pull_down_en = GPIO_PULLDOWN_DISABLE;
    gpio_init_struct.pull_up_en = GPIO_PULLUP_ENABLE;
    
    gpio_config(&gpio_init_struct);     /* 配置XL_INT引脚 */

    /* 上电先读取一次清除中断标志 */
    xl9555_read_byte(r_data, 2);
    
    xl9555_ioconfig(0xF003); // 0xF003-> 1111 0000 0000 0011 对应P0.0/P0.1/P1.4-P1.7 为input其他output
    xl9555_pin_write(BEEP_IO, 1); // 初始化先关闭蜂鸣器
    xl9555_pin_write(SPK_EN_IO, 1); // 蜂鸣器使能信号
}


/**
 * @brief Scan XL9555 keys using the driver's key policy.
 * @param mode nonzero permits repeated detection while held; zero waits for key release.
 * @retval KEY*_PRES for a detected key, or zero when no key is accepted.
 */
uint8_t xl9555_key_scan(uint8_t mode)
{
    uint8_t keyval = 0;
    static uint8_t key_up = 1;                                          /* 按键按松开标志 */

    if (mode)
    {
        key_up = 1;                                                     /* 支持连按 */
    }
    
    if (key_up && (KEY0 == 0 || KEY1 == 0 || KEY2 == 0  || KEY3 == 0 )) /* 按键松开标志为1, 且有任意一个按键按下了 */
    {
        vTaskDelay(10);                                                 /* 去抖动 */
        key_up = 0;

        if (KEY0 == 0)
        {
            keyval = KEY0_PRES;
        }

        if (KEY1 == 0)
        {
            keyval = KEY1_PRES;
        }

        if (KEY2 == 0)
        {
            keyval = KEY2_PRES;
        }

        if (KEY3 == 0)
        {
            keyval = KEY3_PRES;
        }
    }
    else if (KEY0 == 1 && KEY1 == 1 && KEY2 == 1 && KEY3 == 1)          /* 没有任何按键按下, 标记按键松开 */
    {
        key_up = 1;
    }

    return keyval;                                                      /* 返回键值 */
}

/**
 * @brief Pulse the buzzer through the XL9555.
 * @param gaptime beep interval in milliseconds.
 * @retval no return value.
 */
void Beep(uint32_t gaptime)
{
    xl9555_pin_write(BEEP_IO, 0);
    vTaskDelay(pdMS_TO_TICKS(gaptime));
    xl9555_pin_write(BEEP_IO, 1);
}
