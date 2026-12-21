#pragma once

#include "xl9555.h"
#include "driver/gpio.h"

/* AP3216C信息 */
typedef struct _ap3216c_value_t
{
    uint16_t ir;
    uint16_t als;
    uint16_t ps;
} ap3216c_value_t;

/* 相关参数定义 */
#define AP3216C_INT     xl9555_pin_read(AP_INT_IO)
/* AP3216C的7位地址 */
#define AP3216C_ADDR    0X1E                                        

/* 函数声明 */
/**
 * @brief       初始化AP3216C
 * @param       self [in] 已初始化的 I²C 总线，XL9555 可共用此总线。
 * @retval      ESP_OK 初始化成功；ESP_ERR_INVALID_STATE 总线无效；其他值为设备注册或通信错误。
 */
esp_err_t ap3216c_init(i2c_obj_t self);                                 

// bool ap3216c_config(void); /* 仅供 ap3216c.c 内部使用 */

/**
 * @brief       读取AP3216C的数据
 * @param       ir [out] 红外传感器值指针。
 * @param       ps [out] 接近传感器值指针。
 * @param       als [out] 环境光传感器值指针。
 * @retval      ESP_OK 全部读取成功；ESP_ERR_INVALID_ARG 参数为空；其他值为 I²C 错误。
 * @note        读取原始数据，包括ALS,PS和IR
 *              读取失败时三个输出值均保持不变；连续两次采样间隔应大于 112.5 ms。
 */
esp_err_t ap3216c_read_data(uint16_t *ir, uint16_t *ps, uint16_t *als);  /* 读取AP3216C的数据 */
