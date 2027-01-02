#include "ota_service.h"
#include "esp_log.h"
#include <stdint.h>
#include <string.h>
#include <errno.h>
#include <stdlib.h>
#include "wifi_service.h"
#include "esp_http_client.h"
#include "esp_https_ota.h"
#include "esp_ota_ops.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

/*
server_cert.pem
       ↓
CMake 构建处理
       ↓
生成汇编数据文件
       ↓
参与编译、链接
       ↓
esp32s3_monitor_c.bin
       ↓
烧录至 Flash
*/
/**
 * 这里是把证书作为EMBED_TXFILES嵌入应用程序(see CMakeList.txt)，并自动生成对应的链接符号
 */
static const char *TAG = "OTA_SERVICE";
/* 嵌入固件的服务器证书起始地址 */
// asm(...) 指定它对应的底层链接符号名称
extern const uint8_t server_cert_pem_start[] asm("_binary_server_cert_pem_start");
/* 嵌入固件的服务器证书结束地址 */
extern const uint8_t server_cert_pem_end[] asm("_binary_server_cert_pem_end");

static portMUX_TYPE status_lock = portMUX_INITIALIZER_UNLOCKED;
static ota_status_t status;
static esp_app_desc_t offered_image;

ota_status_t ota_service_status(void)
{
    portENTER_CRITICAL(&status_lock);
    // 读取当前ota状态的快照，内容包括ota的阶段、版本号以及错误码
    ota_status_t snapshot = status;
    portEXIT_CRITICAL(&status_lock);
    return snapshot;
}

/**
 * 写入OTA状态，有写有读，这里和读取的函数ota_service_status都加了锁
 */
static void publish_status(ota_phase_t phase, unsigned long version, int progress, esp_err_t error)
{
    portENTER_CRITICAL(&status_lock);
    status = (ota_status_t){
        .phase = phase, 
        .version = version, 
        .ota_update_progress = progress, 
        .error = error
    };
    portEXIT_CRITICAL(&status_lock);
}

/**
 * 解析最多32位的版本号，目前只支持解析整数
 * @retval 解析成功返回true，解析失败或者版本号不符合要求返回false
 */
static bool parse_version(const char version[32], unsigned long *value)
{
    size_t len = strnlen(version, 32);
    if (len == 0 || len == 32 || strspn(version, "0123456789") != len){
        return false;
    }
    errno = 0;
    unsigned long number = strtoul(version, NULL, 10);
    if (errno == ERANGE) return false;

    *value = number;
    return true;
}

/**
 * @brief 结束连接
 */
static esp_err_t ota_service_connection_abort(esp_https_ota_handle_t handle)
{

    esp_err_t err = esp_https_ota_abort(handle);
    if (err == ESP_OK){
        ESP_LOGI(TAG, "Client abort from normal process.");
    }else{
        ESP_LOGW(TAG, "Client abort failed: %s", esp_err_to_name(err));
    }
    return err;
}

/**
 * @brief 通过 HTTPS 读取服务器固件的描述信息，并与当前固件比较。
 * @retval ESP_OK 成功读取并完成比较。
 * @retval 其他值 HTTPS OTA 操作失败。
 */
static esp_err_t ota_check_image(bool install)
{
    const esp_app_desc_t *running = esp_app_get_description();
    ESP_LOGI(TAG, "Running image: project = %s, version = %s", running->project_name, running->version);
    /**
     * 这里method不能再给HTTP_METHOD_HEAD，因为固件项目名和版本号保存在.bin的镜像头里
     * 客户端需要通过GET读取正文开头，单靠HTTP响应头只能得到长度等信息
     * */
    const esp_http_client_config_t http_config = {
        .url = "https://10.214.97.84:8070/firmware.bin",
        // .method = HTTP_METHOD_HEAD,
        .cert_pem = (const char *)server_cert_pem_start,
        .timeout_ms = 10000,
        .buffer_size = 4096
    };
    esp_https_ota_config_t ota_config = {
        .http_config = &http_config,
    };
    esp_https_ota_handle_t handle = NULL;
    // 建立http会话
    esp_err_t err = esp_https_ota_begin(&ota_config, &handle);
    if (err != ESP_OK){
        ESP_LOGE(TAG, "OTA begin failed: %s", esp_err_to_name(err));
        return err;
    }
    
    esp_app_desc_t incoming;
    // 从服务器镜像头取得项目名和版本存到incoming里面
    err = esp_https_ota_get_img_desc(handle, &incoming);
    if (err != ESP_OK){
        ESP_LOGE(TAG, "Read image description failed: %s", esp_err_to_name(err));
        ota_service_connection_abort(handle);
        return err;
    }else{
        // ESP_LOGI(TAG, "Running image: project = %s, version = %s", running->project_name, running->version);
        ESP_LOGI(TAG, "Server image: project = %.32s, version = %.32s", incoming.project_name, incoming.version);
        // 比较目前（running）的和即将上传（incoming）的
        unsigned long cur_ver, ser_ver;
        if (!parse_version(running->version, &cur_ver) || !parse_version(incoming.version, &ser_ver)){
            ESP_LOGW(TAG, "Invaild numeric version, skipping update.");
            ota_service_connection_abort(handle);
            return ESP_ERR_INVALID_VERSION;
        }
        if (strcmp(running->project_name, incoming.project_name) != 0){
            ESP_LOGW(TAG, "Image belongs to another project, skipping.");
            ota_service_connection_abort(handle);
            return ESP_ERR_INVALID_VERSION;
        } else if (ser_ver <= cur_ver || !install) { 
            // running的版本更高或者install请求为false时
            err = ota_service_connection_abort(handle);
            if (err == ESP_OK) {
                offered_image = incoming;
                publish_status(ser_ver > cur_ver ? OTA_AVAILABLE : OTA_UP_TO_DATE,
                               ser_ver, 0, ESP_OK);
            }
            return err;
        } else { // server的版本更高或者install请求为true时
            /*
            安装新版本前检查：
            1. 版本字符串 和 2. app_elf_sha256 是否与offered_image一致
            如果只是改了内容而没有改版本号就推到服务器上，可能让客户端错过更新，两次代码内容不一样，elf通常也会不一样
            就是用来核对“按下确认时，服务器提供的还是不是刚才看到的那次构建

            同一个版本号但不同构建也可能被拒绝，以免安装用户确认之后才被替换的构建
            */ 
            if (memcmp(incoming.app_elf_sha256, offered_image.app_elf_sha256,
                       sizeof(incoming.app_elf_sha256)) != 0 ||
                strncmp(incoming.version, offered_image.version, sizeof(incoming.version)) != 0) {
                ota_service_connection_abort(handle);
                return ESP_ERR_INVALID_VERSION;
            }
            
            /* 检查通过正式开始从服务器获取新版固件 */
            ESP_LOGI(TAG, "Attempting to download update from %s", http_config.url);

            esp_err_t ota_progress_status;
            const TickType_t log_interval = pdMS_TO_TICKS(2000);
            const TickType_t stall_timeout = pdMS_TO_TICKS(30000);
            TickType_t last_log = xTaskGetTickCount();
            TickType_t last_increase_log = last_log;
            int last_got_bytes = esp_https_ota_get_image_len_read(handle);
            const int total_size = esp_https_ota_get_image_size(handle);
            if (total_size == -1){
                ESP_LOGE(TAG, "failure or chunked encoding.");
                // return ESP_ERR_HTTPS_OTA_IN_PROGRESS;
            }
            do{
                ota_progress_status = esp_https_ota_perform(handle);
                if (ota_progress_status != ESP_ERR_HTTPS_OTA_IN_PROGRESS) break;

                TickType_t now = xTaskGetTickCount();
                int new_read_bytes = esp_https_ota_get_image_len_read(handle);

                if (new_read_bytes > last_got_bytes){
                    last_got_bytes = new_read_bytes;
                    last_increase_log = now;
                }else if (now - last_increase_log >= stall_timeout){ 
                    // 接收的字节连续30s没有增长，abort
                    ESP_LOGW(TAG, "OTA stalled at %d bytes for 30 secs", last_got_bytes);
                    ota_service_connection_abort(handle);
                    return ESP_ERR_TIMEOUT;
                }
                if (now - last_log >= log_interval){
                    if (total_size > 0 && new_read_bytes >= 0){
                        int percent = (int)((int64_t)new_read_bytes * 100 / total_size);
                        // status.ota_update_progress = percent;
                        publish_status(OTA_INSTALLING, ser_ver, percent, ESP_OK);
                        ESP_LOGI(TAG, "current progress: %d%%", percent);
                    }else if(total_size <= 0) {
                        ESP_LOGW(TAG, "total size of incoming image unknown");
                        publish_status(OTA_INSTALLING, ser_ver, 0, ESP_OK);
                    }
                    last_log = now;
                }
                vTaskDelay(pdMS_TO_TICKS(1));
            }while(ota_progress_status ==  ESP_ERR_HTTPS_OTA_IN_PROGRESS);
            if (ota_progress_status != ESP_OK){
                ESP_LOGE(TAG, "OTA download failed: %s", esp_err_to_name(ota_progress_status));
                ota_service_connection_abort(handle);
                return ota_progress_status;
            }
            if (!esp_https_ota_is_complete_data_received(handle)){
                ESP_LOGE(TAG, "OTA image download incomplete");
                ota_service_connection_abort(handle);
                return ESP_FAIL;
            }
            err = esp_https_ota_finish(handle);
            if (err != ESP_OK){
                ESP_LOGE(TAG, "OTA finish failed: %s", esp_err_to_name(err));
                return err;
            }
            publish_status(OTA_READY_TO_RESTART, ser_ver, 100, ESP_OK);
            ESP_LOGI(TAG, "Update ready; waiting for restart confirmation");
            return ESP_OK;
        }
    }
}

static void ota_worker(void *arg)
{
    bool install = (uintptr_t)arg != 0;
    esp_err_t err;

    // if (!wifi_service_is_connected()){
    //     ESP_LOGW(TAG, "Wifi is not connected, cannot start OTA");
    //     publish_status(OTA_FAILED, 0, 0, ESP_ERR_WIFI_NOT_CONNECT);
    //     vTaskDelete(NULL);
    //     return;
    // }else{
    //     if (wifi_service_wait_ota_ready(30000)) {
    //     err = ota_check_image(install);
    // }
    //     if (err != ESP_OK) {
    //         ESP_LOGW(TAG, "OTA request failed: %s", esp_err_to_name(err));
    //         publish_status(OTA_FAILED, 0, 0, err);
    //     }
    // }

    if (!wifi_service_is_connected()){
        ESP_LOGW(TAG, "Wifi is not connected, cannot start OTA");
        publish_status(OTA_FAILED, 0, 0, ESP_ERR_WIFI_NOT_CONNECT);
        vTaskDelete(NULL);
        return;
    }

    if (wifi_service_wait_ota_ready(30000)){
        err = ota_check_image(install);
    }else{
        ESP_LOGW(TAG, "WiFi or SNTP not ready within timeout");
        err = ESP_ERR_TIMEOUT;
    }
    if (err != ESP_OK){
        ESP_LOGW(TAG, "OTA request failed: %s", esp_err_to_name(err));
        publish_status(OTA_FAILED, 0, 0, err);
    }

    vTaskDelete(NULL);
}

static void start_request(bool install)
{
    portENTER_CRITICAL(&status_lock);
    bool busy = status.phase == OTA_CHECKING || status.phase == OTA_INSTALLING;
    bool is_waiting_to_restart = status.phase == OTA_READY_TO_RESTART;
    /**
     * allowed 表示当前状态下，是否允许启动这一次的ota后台任务
     * install -false:用户请求检查版本。只要没有正在检查、没有正在安装，也没有已下载等待重启的固件，allowed就是true
     *         -true:用户请求确认安装。只有当前状态是OTA_AVAILABLE，也就是已检查到新版，allowed才是true
     */
    bool allowed = !busy && !is_waiting_to_restart && (!install || status.phase == OTA_AVAILABLE);
    if (allowed) {
        status.phase = install ? OTA_INSTALLING : OTA_CHECKING;
    }
    portEXIT_CRITICAL(&status_lock);
    if (allowed && xTaskCreate(ota_worker, "ota", 8192, (void *)(uintptr_t)install,
                               4, NULL) != pdPASS) {
        publish_status(OTA_FAILED, 0, 0, ESP_ERR_NO_MEM);
    }
}

void ota_service_check(void)
{
    start_request(false);
}

void ota_service_confirm(void)
{
    start_request(true);
}

void ota_service_restart(void)
{
    if (ota_service_status().phase == OTA_READY_TO_RESTART) {
        esp_restart();
    }
}

 /**
  * 自检需要完成的工作是：新版固件第一次启动后，是否已经能完成这台设备最重要的本地操作，可以确认这个版本可用？
  * @param[in] diagnostic ota服务自检函数，如果传入的diagnostic自检通过，则继续运行，如果fail，那就rollback
  * @param[in] init_result 传入diagnostic函数的参数
  * @retval ESP_OK 当前镜像已通过确认，或者这次启动无需确认; ESP_ERR_INVALID_STATE 当正在运行的程序读到除了ESP_OTA_IMG_PENDING_VERIFY、ESP_OTA_IMG_VALID以及ESP_OTA_IMG_UNDEFINED之外的异常状态
  */
esp_err_t ota_service_self_check(ota_diagnostic_fn_t diagnostic, esp_err_t init_result)
{
    esp_err_t err;
    const esp_partition_t *ota_partition = esp_ota_get_running_partition();
    esp_ota_img_states_t ota_state;
    err = esp_ota_get_state_partition(ota_partition, &ota_state);
    if (err != ESP_OK){
        ESP_LOGW(TAG, "error occured when getting state of partition: %s", esp_err_to_name(err));
        return err;
    }
    switch (ota_state)
    {
    case ESP_OTA_IMG_PENDING_VERIFY:
        break;
    case ESP_OTA_IMG_VALID:
        return ESP_OK;
    case ESP_OTA_IMG_UNDEFINED:
        return ESP_OK;
    default:
        // 启用回滚时，正在运行的应用通常不应读到 NEW、INVALID 或 ABORTED
        ESP_LOGE(TAG, "Unexpected OTA state %d for running partition: %s", (int)ota_state, ota_partition->label);
        return ESP_ERR_INVALID_STATE;
    }
    esp_err_t diagnostic_err = diagnostic(init_result);
    if (diagnostic_err != ESP_OK){ 
        ESP_LOGE(TAG, "Self-test failed: %s, starting rollback", esp_err_to_name(diagnostic_err));
        return esp_ota_mark_app_invalid_rollback_and_reboot();
    }
    ESP_LOGI(TAG, "Self-test passed; confirming running image");
    return esp_ota_mark_app_valid_cancel_rollback();

}