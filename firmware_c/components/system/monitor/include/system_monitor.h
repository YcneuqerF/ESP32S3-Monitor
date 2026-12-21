#pragma once

#include "device_status.h"

/**
 * @brief 初始化芯片温度传感器和 CPU 负载采样互斥锁。
 * @retval 无。
 */
void system_monitor_init(void);

/**
 * @brief 采集温度、CPU、内存和复位原因等设备状态。
 * @retval 本次采集的设备状态。
 */
DeviceStatus system_monitor_collect(void);
