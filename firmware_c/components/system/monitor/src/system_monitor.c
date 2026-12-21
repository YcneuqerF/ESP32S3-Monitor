#include "system_monitor.h"

#include "esp_heap_caps.h"
#include "esp_clk_tree.h"
#include "esp_log.h"
#include "esp_psram.h"
#include "esp_system.h"
#include "esp_flash.h"
#include "esp_timer.h"
#include "esp_ipc.h"
#include "driver/temperature_sensor.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/semphr.h"

#define CPU_LOAD_MIN_SAMPLE_US 250000LL

typedef struct {
    uint64_t idle_us;
    int64_t time_us;
} cpu_runtime_sample_t;

static const char tag[] = "SystemMonitor";
static temperature_sensor_handle_t temperatureSensor = NULL;
static SemaphoreHandle_t cpu_sample_mutex;
static cpu_runtime_sample_t previous_cpu_sample[2];
static float previous_cpu_load[2];
static bool cpu_sample_valid[2];

static float read_temperature(void);
static void read_cpu_status(DeviceStatus *status);
static void capture_core_idle_time(void *arg);
static float update_core_load(unsigned core, const cpu_runtime_sample_t *current);
static void read_memory_status(DeviceStatus *status);
static void read_reset_status(DeviceStatus *status);

/**
 * @brief Install and enable the on-chip temperature sensor.
 * @retval no return value.
 */
void system_monitor_init(void)
{
    cpu_sample_mutex = xSemaphoreCreateMutex();
    ESP_ERROR_CHECK(cpu_sample_mutex != NULL ? ESP_OK : ESP_ERR_NO_MEM);

    /* 1. 设置测试温度的最大值和最小值 */
    const temperature_sensor_config_t config = TEMPERATURE_SENSOR_CONFIG_DEFAULT(10, 80);
    /* 2. 使能温度传感器 */
    if (temperature_sensor_install(&config, &temperatureSensor) != ESP_OK ||
        temperature_sensor_enable(temperatureSensor) != ESP_OK) { 
        ESP_LOGW(tag, "Internal temperature sensor is unavailable");
        temperatureSensor = NULL;
    }
}

/**
 * @brief Capture uptime, CPU, memory, reset, and temperature status.
 * @retval current device status snapshot.
 */
DeviceStatus system_monitor_collect(void)
{
    DeviceStatus status = {0};
    status.uptimeMs = (uint64_t)(esp_timer_get_time() / 1000);
    status.temperature = read_temperature();
    read_cpu_status(&status);
    read_memory_status(&status);
    read_reset_status(&status);
    return status;
}

/**
 * @brief 读取芯片内部温度传感器。
 * @retval 摄氏温度；传感器不可用或读取失败时返回 0。
 */
static float read_temperature(void)
{
    float value = 0.0F;
    /* 3.获取传感器数据 */
    if (temperatureSensor != NULL &&
        temperature_sensor_get_celsius(temperatureSensor, &value) == ESP_OK) {
        return value;
    }
    return 0.0F;
}

/**
 * @brief 填充 CPU 主频和核心负载字段。
 * @param status [out] 待更新的设备状态。
 * @retval 无。
 */
static void read_cpu_status(DeviceStatus *status)
{
    esp_chip_info(&(status->cpu.chip_info)); 
    uint32_t frequency_hz = 0;
    esp_err_t err = esp_clk_tree_src_get_freq_hz(SOC_MOD_CLK_CPU,
                                                 ESP_CLK_TREE_SRC_FREQ_PRECISION_CACHED,
                                                 &frequency_hz);
    status->cpu.frequencyMHz = err == ESP_OK ? frequency_hz / 1000000U : 0U;
    if (err != ESP_OK) {
        ESP_LOGW(tag, "Cannot read CPU frequency: %s", esp_err_to_name(err));
    }
    if (cpu_sample_mutex == NULL) {
        return;
    }
    xSemaphoreTake(cpu_sample_mutex, portMAX_DELAY);
    cpu_runtime_sample_t current[2];
    float load[2] = {previous_cpu_load[0], previous_cpu_load[1]};
    for (unsigned core = 0; core < 2U; ++core) {
        /* IPC 使目标核心的空闲任务切出，先结算其本次运行时间。 */
        if (esp_ipc_call_blocking(core, capture_core_idle_time, &current[core]) == ESP_OK) {
            load[core] = update_core_load(core, &current[core]);
        }
    }
    status->cpu.core0Load = load[0];
    status->cpu.core1Load = load[1];
    xSemaphoreGive(cpu_sample_mutex);
}

/**
 * @brief 在目标核心读取空闲任务累计运行时间和采样时刻。
 * @param arg [out] 指向该核心的 cpu_runtime_sample_t。
 * @retval 无。
 */
static void capture_core_idle_time(void *arg)
{
    cpu_runtime_sample_t *sample = (cpu_runtime_sample_t *)arg;
    const BaseType_t core = xPortGetCoreID();
    // 当前核心空闲任务自启动以来累计运行的时间
    sample->idle_us = (uint64_t)ulTaskGetIdleRunTimeCounterForCore(core);
    // 本次采样时的单调时间
    sample->time_us = esp_timer_get_time();
}

/**
 * @brief 根据相邻两次采样间的空闲时间比例更新单核负载。
 * @param core [in] 核心编号，0 或 1。
 * @param current [in] 本次采样。
 * @retval 本次可用的负载百分比；采样间隔太短时返回上次结果。
 */
static float update_core_load(unsigned core, const cpu_runtime_sample_t *current)
{
    if (!cpu_sample_valid[core]) {
        previous_cpu_sample[core] = *current;
        cpu_sample_valid[core] = true;
        return 0.0F; /* 第一次采样只建立基线。 */
    }
    // 采样时间间隔
    const int64_t elapsed_us = current->time_us - previous_cpu_sample[core].time_us;
    // 采样时间间隔太短则返回上次结果
    if (elapsed_us < CPU_LOAD_MIN_SAMPLE_US) {
        return previous_cpu_load[core];
    }
    // 空闲时间
    const uint64_t idle_us = current->idle_us - previous_cpu_sample[core].idle_us;
    const double idle_ratio = (double)idle_us / (double)elapsed_us;
    const double bounded_idle_ratio = idle_ratio > 1.0 ? 1.0 : idle_ratio;
    previous_cpu_load[core] = (float)((1.0 - bounded_idle_ratio) * 100.0);
    previous_cpu_sample[core] = *current;
    return previous_cpu_load[core];
}

/**
 * @brief 读取堆内存和 PSRAM 状态。
 * @param status [out] 待更新的设备状态。
 * @retval 无。
 */
static void read_memory_status(DeviceStatus *status)
{
    esp_err_t ret = esp_flash_get_size(NULL, &(status->memory.flash_size)); 
    if (ret != ESP_OK){
        ESP_LOGW(tag, "Cannot get flash size: %s", esp_err_to_name(ret));
    }
    status->memory.freeHeap = esp_get_free_heap_size();
    status->memory.minimumFreeHeap = esp_get_minimum_free_heap_size();
    status->memory.freePsram = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    status->memory.psram_size = esp_psram_get_size();
}

/**
 * @brief 填充本次启动的复位原因。
 * @param status [out] 待更新的设备状态。
 * @retval 无。
 */
static void read_reset_status(DeviceStatus *status)
{
    status->resetReason = (uint32_t)esp_reset_reason();
}
