/*
 * EnviroGuard - Task 1: Sensor Reading Task
 *
 * Woken every SENSOR_PERIOD_MS by a FreeRTOS software timer (task
 * notification), so the task is event driven and uses no fixed delay loop.
 * Each sample is
 *   - written to the cloud mailbox queue with xQueueOverwrite() (cloud_task
 *     only ever needs the newest value), and
 *   - appended to the alert queue (alert_task must see every sample in order).
 */
#include "esp_log.h"
#include "dht.h"
#include "app_config.h"
#include "app_shared.h"

static const char *TAG = "sensor";

void sensor_task(void *arg)
{
    sensor_sample_t s = {0};
    dht_init(PIN_DHT, DHT_MODEL_DHT11);

    while (1) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);          /* wait for the timer */

        s.seq++;
        esp_err_t err = dht_read(&s.temperature_c, &s.humidity_pct);
        s.valid = (err == ESP_OK);
        if (s.valid) {
            ESP_LOGI(TAG, "#%lu  %.1f C  %.0f %%", (unsigned long)s.seq,
                     s.temperature_c, s.humidity_pct);
        } else {
            ESP_LOGW(TAG, "#%lu  DHT11 read failed (%s)", (unsigned long)s.seq,
                     esp_err_to_name(err));
        }

        xSemaphoreTake(g_state_mutex, portMAX_DELAY);
        if (s.valid) {
            g_state.temperature_c = s.temperature_c;
            g_state.humidity_pct  = s.humidity_pct;
        }
        g_state.sensor_ok = s.valid;
        xSemaphoreGive(g_state_mutex);

        xQueueOverwrite(g_cloud_sample_q, &s);             /* latest value only  */
        if (xQueueSend(g_alert_sample_q, &s, 0) != pdPASS) /* never block here   */
            ESP_LOGW(TAG, "Alert queue full - sample skipped");
        xTaskNotifyGive(g_display_task);                   /* refresh the OLED   */
    }
}
