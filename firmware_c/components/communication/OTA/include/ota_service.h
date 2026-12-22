#ifndef _OTA_SERVICE_H_
#define _OTA_SERVICE_H_

#include "esp_err.h"
typedef enum {
    OTA_IDLE, 
    OTA_CHECKING, 
    OTA_AVAILABLE, 
    OTA_UP_TO_DATE, 
    OTA_INSTALLING, 
    OTA_READY_TO_RESTART,
    OTA_FAILED
} ota_phase_t;

typedef struct {
    ota_phase_t phase;
    unsigned long version;
    int ota_update_progress;
    esp_err_t error;
} ota_status_t;

/** Snapshot for the LCD task. */
ota_status_t ota_service_status(void);
/** Check asynchronously; repeated requests while busy are ignored. */
void ota_service_check(void);
/** Install only the image identified by the most recent successful check. */
void ota_service_confirm(void);
/** Reboot into the verified image after user confirmation. */
void ota_service_restart(void);

/**
 * pointer of the diagnostic funciton, use to act as a parameter to ota_service_self_check
 */
typedef esp_err_t (*ota_diagnostic_fn_t)(esp_err_t init_result);

esp_err_t ota_service_self_check(ota_diagnostic_fn_t diagnostic, esp_err_t init_result);

#endif