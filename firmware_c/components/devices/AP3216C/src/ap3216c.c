#include "ap3216c.h"


i2c_obj_t ap3216c_master;
static i2c_master_dev_handle_t ap3216c_dev_handle;

#define AP3216C_I2C_TIMEOUT_MS 400
#define AP3216C_TAG "ap3216c"

/**
 * @brief       从 AP3216C 的指定寄存器读取一个字节。
 * @param       data [out] 接收数据的地址。
 * @param       reg [in] 寄存器地址。
 * @retval      ESP_OK 读取成功；其他值表示参数、状态或总线错误。
 * @note        读取间隔至少要大于112.5ms，因为AP3216C内部完成一次ALS+PS+IR的数据转换，需要112.5ms
 */
static esp_err_t ap3216c_read_one_byte(uint8_t* data, uint8_t reg)
{
    if (data == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (ap3216c_dev_handle == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    /* 写入寄存器地址，重复 START 后读取一个数据字节。 */
    return i2c_master_transmit_receive(ap3216c_dev_handle, &reg, 1,
                                       data, 1, AP3216C_I2C_TIMEOUT_MS);
}

/**
 * @brief       向 AP3216C 的指定寄存器写入一个字节。
 * @param       reg [in] 寄存器地址。
 * @param       data [in] 要写入的数据。
 * @retval      ESP_OK 写入成功；其他值表示状态或总线错误。
 */
static esp_err_t ap3216c_write_one_byte(uint8_t reg, uint8_t data)
{
    if (ap3216c_dev_handle == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    /* 连续发送寄存器地址和数据，由驱动生成 STOP。 */
    i2c_master_transmit_multi_buffer_info_t bufs[2] = {
        {.write_buffer = &reg, .buffer_size = 1},
        {.write_buffer = &data, .buffer_size = 1},
    };

    return i2c_master_multi_buffer_transmit(ap3216c_dev_handle, bufs, 2,
                                             AP3216C_I2C_TIMEOUT_MS);
}

/**
 * @brief       初始化AP3216C
 * @param       无
 * @retval      ture, 成功;
                false, 失败;
*/
static bool ap3216c_config(void)
{
    uint8_t temp = 0;
    
    if (ap3216c_write_one_byte(0x00, 0X04) != ESP_OK) { /* 复位 AP3216C */
        return false;
    }
    vTaskDelay(pdMS_TO_TICKS(50)); /* AP3216C 复位至少需要 10 ms */
    if (ap3216c_write_one_byte(0x00, 0X03) != ESP_OK || /* 开启 ALS、PS+IR */
        ap3216c_read_one_byte(&temp, 0X00) != ESP_OK) { /* 读回配置寄存器 */
        return false;
    }

    if (temp == 0X03)
    {
        ESP_LOGI(AP3216C_TAG, "AP3216C success!!!");
        return true;                       /* AP3216C正常 */
    }
    else
    {
        ESP_LOGE(AP3216C_TAG, "AP3216C fail!!!");
        return false;                       /* AP3216C失败 */
    }
} 

/**
 * @brief Ap3216c read data.
 * @param[out] ir  infrared reading.
 * @param[out] ps proximity reading.
 * @param[out] als ambient-light reading.
 * @retval ESP_OK on success; an ESP_ERR_* code on failure.
 */
esp_err_t ap3216c_read_data(uint16_t *ir, uint16_t *ps, uint16_t *als)
{
    if (ir == NULL || ps == NULL || als == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    uint8_t buf[6] = {0};
    uint8_t i;

    for (i = 0; i < 6; i++)
    {
        // 从0x0A开始的6个字节分别是IR ALS PS三个寄存器的低高位数据
        esp_err_t err = ap3216c_read_one_byte(&buf[i], (uint8_t)(0X0A + i));
        if (err != ESP_OK) {
            return err;
        }
    }

    if (buf[0] & 0X80)
    {
        *ir = 0;                                                    /* IR_OF位为1,则数据无效 */
    }
    else 
    {
        *ir = ((uint16_t)buf[1] << 2) | (buf[0] & 0X03);            /* 读取IR传感器的数据   */
    }

    *als = ((uint16_t)buf[3] << 8) | buf[2];                        /* 读取ALS传感器的数据   */ 

    if (buf[4] & 0x40) 
    {
        *ps = 0;                                                    /* IR_OF位为1,则数据无效 */
    }
    else
    {
        *ps = ((uint16_t)(buf[5] & 0X3F) << 4) | (buf[4] & 0X0F);   /* 读取PS传感器的数据 */
    }

    return ESP_OK;
}


/**
 * @brief Ap3216c init.
 * @param self shared I2C bus object.
 * @retval ESP_OK on success; an ESP_ERR_* code on failure.
 */
esp_err_t ap3216c_init(i2c_obj_t self)
{
    if (self.init_flag != ESP_OK || self.bus_handle == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    esp_err_t err;
    if (ap3216c_dev_handle != NULL) {
        err = i2c_master_bus_rm_device(ap3216c_dev_handle);
        if (err != ESP_OK) {
            return err;
        }
        ap3216c_dev_handle = NULL;
    }
    ap3216c_master = self;
    i2c_device_config_t dev_config = {0};
    dev_config.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    dev_config.device_address = AP3216C_ADDR;
    dev_config.scl_speed_hz = IIC_FREQ;
    err = i2c_master_bus_add_device(self.bus_handle, &dev_config,
                                    &ap3216c_dev_handle);
    if (err != ESP_OK) {
        ap3216c_dev_handle = NULL;
        return err;
    }

    if (!ap3216c_config()) {
        ESP_LOGE(AP3216C_TAG, "ap3216c init fail!!!");
        err = i2c_master_bus_rm_device(ap3216c_dev_handle);
        if (err != ESP_OK) {
            return err;
        }
        ap3216c_dev_handle = NULL;
        return ESP_FAIL;
    }
    return ESP_OK;
}
