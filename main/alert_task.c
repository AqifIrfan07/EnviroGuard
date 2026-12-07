/*
 * EnviroGuard - Task 3: Push Notification Task
 *
 * Receives every sample through the alert queue and decides whether the user
 * must be told. Notifications are sent only on a state CHANGE (with
 * hysteresis), never on every sample, e.g.
 *   "Warning! High Temperature Detected: 33.0°C"
 *   "Temperature back to normal: 30.5°C"
 * They are delivered with esp_rmaker_raise_alert() as RainMaker push
 * notifications, logged with ESP_LOGW (so they also appear in ESP Insights)
 * and shown on the OLED. If the cloud is down the latest message is kept and
 * sent as soon as the connection returns.
 */
#include <stdio.h>
#include <string.h>
#include "esp_log.h"
#include "esp_rmaker_core.h"
#include "app_config.h"
#include "app_shared.h"

static const char *TAG = "alert";

static char s_pending[96];                 /* alert waiting for the cloud */

static void notify_user(const char *push_msg, const char *oled_msg, bool enabled)
{
    ESP_LOGW(TAG, "%s", push_msg);
    app_show_popup(oled_msg);
    if (!enabled) return;
    if (xEventGroupGetBits(g_sys_events) & SYS_CLOUD_UP_BIT) {
        if (esp_rmaker_raise_alert(push_msg) == ESP_OK) { s_pending[0] = '\0'; return; }
    }
    strlcpy(s_pending, push_msg, sizeof s_pending);    /* retry when online */
}

void alert_task(void *arg)
{
    sensor_sample_t s;
    bool temp_alarm = false, hum_alarm = false, fault = false;
    int fail_count = 0;
    char push[96], oled[24];

    while (1) {
        xQueueReceive(g_alert_sample_q, &s, portMAX_DELAY);

        xSemaphoreTake(g_state_mutex, portMAX_DELAY);
        int  t_lim   = g_state.temp_high_c;
        int  h_lim   = g_state.hum_high_pct;
        bool enabled = g_state.alerts_enabled;
        xSemaphoreGive(g_state_mutex);

        /* deliver an alert that was raised while offline */
        if (s_pending[0] && enabled && (xEventGroupGetBits(g_sys_events) & SYS_CLOUD_UP_BIT) &&
            esp_rmaker_raise_alert(s_pending) == ESP_OK)
            s_pending[0] = '\0';

        /* ---- sensor health ---- */
        if (!s.valid) {
            if (++fail_count == SENSOR_FAULT_LIMIT) {
                fault = true;
                notify_user("Warning! Climate sensor not responding - check the DHT11",
                            "SENSOR FAULT", enabled);
            }
        } else {
            if (fault) notify_user("Climate sensor is working again", "Sensor OK", enabled);
            fault = false;
            fail_count = 0;

            /* ---- temperature (with hysteresis) ---- */
            if (!temp_alarm && s.temperature_c > t_lim) {
                temp_alarm = true;
                snprintf(push, sizeof push, "Warning! High Temperature Detected: %.1f°C", s.temperature_c);
                snprintf(oled, sizeof oled, "HIGH TEMP %.1fC", s.temperature_c);
                notify_user(push, oled, enabled);
            } else if (temp_alarm && s.temperature_c < t_lim - TEMP_HYSTERESIS_C) {
                temp_alarm = false;
                snprintf(push, sizeof push, "Temperature back to normal: %.1f°C", s.temperature_c);
                notify_user(push, "Temp normal", enabled);
            }

            /* ---- humidity (with hysteresis) ---- */
            if (!hum_alarm && s.humidity_pct > h_lim) {
                hum_alarm = true;
                snprintf(push, sizeof push, "Warning! High Humidity Detected: %.0f%%", s.humidity_pct);
                snprintf(oled, sizeof oled, "HIGH HUMID %.0f%%", s.humidity_pct);
                notify_user(push, oled, enabled);
            } else if (hum_alarm && s.humidity_pct < h_lim - HUM_HYSTERESIS_PCT) {
                hum_alarm = false;
                snprintf(push, sizeof push, "Humidity back to normal: %.0f%%", s.humidity_pct);
                notify_user(push, "Humidity normal", enabled);
            }
        }

        /* ---- comfort status for the app and the OLED ---- */
        const char *status = fault ? "Sensor Error"
                           : temp_alarm ? "Too Hot"
                           : hum_alarm ? "Too Humid"
                           : (s.valid && s.temperature_c >= COMFORT_WARM_C) ? "Warm"
                           : "Comfortable";
        xSemaphoreTake(g_state_mutex, portMAX_DELAY);
        strlcpy(g_state.status, status, sizeof g_state.status);
        xSemaphoreGive(g_state_mutex);

        /* ---- automatic alarm (buzzer + red LED) ---- */
        if (temp_alarm || hum_alarm) {
            xEventGroupSetBits(g_sys_events, SYS_ALARM_AUTO_BIT);
        } else {
            xEventGroupClearBits(g_sys_events, SYS_ALARM_AUTO_BIT | SYS_ALARM_MUTED_BIT);
        }
        alarm_update_siren();
    }
}
