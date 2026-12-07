/*
 * EnviroGuard - Task 5: OTA Update Task
 *
 * RainMaker downloads and installs OTA images itself (esp_rmaker_ota_enable_default()).
 * Its events are forwarded through a queue to this task, which shows the
 * progress on the OLED, marks the OTA in the system event group (so other
 * tasks can see it) and logs the result for ESP Insights.
 * The firmware version (PROJECT_VER in the top CMakeLists.txt) is shown at
 * boot, so a successful update is visible on the device.
 */
#include <string.h>
#include "esp_log.h"
#include "esp_event.h"
#include "esp_rmaker_ota.h"
#include "app_config.h"
#include "app_shared.h"

static const char *TAG = "ota";

static void ota_event_handler(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    ota_evt_t e = {0};
    switch (id) {
    case RMAKER_OTA_EVENT_STARTING:       e.type = OTA_EVT_STARTING; break;
    case RMAKER_OTA_EVENT_IN_PROGRESS:    e.type = OTA_EVT_PROGRESS; break;
    case RMAKER_OTA_EVENT_SUCCESSFUL:     e.type = OTA_EVT_SUCCESS;  break;
    case RMAKER_OTA_EVENT_FAILED:         e.type = OTA_EVT_FAILED;   break;
    case RMAKER_OTA_EVENT_REJECTED:       e.type = OTA_EVT_REJECTED; break;
    case RMAKER_OTA_EVENT_REQ_FOR_REBOOT: e.type = OTA_EVT_REBOOT;   break;
    default: return;
    }
    xQueueSend(g_ota_q, &e, 0);       /* event loop must never block */
}

void ota_register_events(void)
{
    ESP_ERROR_CHECK(esp_event_handler_register(RMAKER_OTA_EVENT, ESP_EVENT_ANY_ID,
                                               ota_event_handler, NULL));
}

void ota_task(void *arg)
{
    ota_evt_t e;
    ESP_LOGI(TAG, "Running firmware version %s", rmaker_firmware_version());

    while (1) {
        xQueueReceive(g_ota_q, &e, portMAX_DELAY);
        switch (e.type) {
        case OTA_EVT_STARTING:
            xEventGroupSetBits(g_sys_events, SYS_OTA_ACTIVE_BIT);
            ESP_LOGI(TAG, "OTA update started");
            app_show_popup("OTA: starting");
            break;
        case OTA_EVT_PROGRESS:
            app_show_popup("OTA: downloading");
            break;
        case OTA_EVT_SUCCESS:
            ESP_LOGI(TAG, "OTA image written successfully");
            app_show_popup("OTA: success");
            break;
        case OTA_EVT_REBOOT:
            ESP_LOGI(TAG, "Rebooting into the new firmware");
            app_show_popup("OTA: rebooting");
            break;
        case OTA_EVT_FAILED:
        case OTA_EVT_REJECTED:
            xEventGroupClearBits(g_sys_events, SYS_OTA_ACTIVE_BIT);
            ESP_LOGW(TAG, "OTA %s", e.type == OTA_EVT_FAILED ? "failed" : "rejected");
            app_show_popup(e.type == OTA_EVT_FAILED ? "OTA: failed" : "OTA: rejected");
            break;
        }
    }
}
