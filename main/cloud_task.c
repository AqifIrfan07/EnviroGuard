/*
 * EnviroGuard - Task 2: Cloud Communication Task
 *
 * Takes the newest sample from the mailbox queue and reports it to
 * RainMaker - but only while the cloud link is up (SYS_CLOUD_UP_BIT) and
 * only when something changed or REPORT_MAX_INTERVAL_MS has passed. This keeps
 * MQTT traffic low and respects RainMaker's reporting limits.
 * After a reconnection the next sample is always reported, so the app is
 * refreshed straight away.
 */
#include <math.h>
#include <string.h>
#include "esp_log.h"
#include "app_config.h"
#include "app_shared.h"

static const char *TAG = "cloud";

void cloud_task(void *arg)
{
    sensor_sample_t s, last = {0};
    char status[sizeof g_state.status], last_status[sizeof g_state.status] = "";
    TickType_t last_report = 0;
    bool was_up = false;

    while (1) {
        xQueueReceive(g_cloud_sample_q, &s, portMAX_DELAY);

        bool up = xEventGroupGetBits(g_sys_events) & SYS_CLOUD_UP_BIT;
        if (!up) { was_up = false; continue; }             /* offline: skip, no blocking */

        xSemaphoreTake(g_state_mutex, portMAX_DELAY);
        strlcpy(status, g_state.status, sizeof status);
        xSemaphoreGive(g_state_mutex);

        TickType_t now = xTaskGetTickCount();
        bool changed = s.valid && (!last.valid ||
                       fabsf(s.temperature_c - last.temperature_c) >= REPORT_TEMP_DELTA_C ||
                       fabsf(s.humidity_pct  - last.humidity_pct)  >= REPORT_HUM_DELTA_PCT);
        bool status_changed = strcmp(status, last_status) != 0;
        bool stale = (now - last_report) >= pdMS_TO_TICKS(REPORT_MAX_INTERVAL_MS);

        if (!was_up || changed || status_changed || stale) {
            rmaker_report_climate(&s, status);
            ESP_LOGI(TAG, "Reported %.1f C, %.0f %%, \"%s\"%s", s.temperature_c,
                     s.humidity_pct, status, was_up ? "" : " (after reconnect)");
            if (s.valid) last = s;
            strlcpy(last_status, status, sizeof last_status);
            last_report = now;
        }
        was_up = true;
    }
}
