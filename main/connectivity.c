/*
 * EnviroGuard - Wi-Fi and cloud connectivity supervisor.
 *
 * Event driven and non-blocking:
 *   Wi-Fi / IP / RainMaker-MQTT events  --bits-->  g_net_events
 *   SW1 (button_task)                   --bits-->  g_net_events
 *   connectivity_task waits on g_net_events with a 1 s timeout and runs a
 *   small recovery state machine with exponential back-off (2 s .. 60 s).
 * It never sleeps on a long delay, so sensing, alerts, control and the cloud
 * task keep running while the link is being recovered.
 *
 * After a power outage nothing special is needed: Wi-Fi credentials and the
 * RainMaker identity are stored in flash (NVS), so on boot the device
 * reconnects, the MQTT session is re-established and normal operation resumes
 * automatically. SW1 lets the user force the same steps by hand:
 *   short press (< 3 s)  re-handshake: disconnect + reconnect Wi-Fi/cloud
 *   hold 3 .. 10 s       Wi-Fi reset: forget the hotspot, start provisioning
 *   hold >= 10 s         factory reset
 */
#include "esp_log.h"
#include "esp_event.h"
#include "esp_wifi.h"
#include "esp_rmaker_utils.h"
#include "esp_rmaker_common_events.h"
#include "app_config.h"
#include "app_shared.h"

static const char *TAG = "conn";

static void net_event_handler(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        xEventGroupClearBits(g_sys_events, SYS_WIFI_UP_BIT | SYS_CLOUD_UP_BIT);
        xEventGroupSetBits(g_net_events, NET_EVT_WIFI_DOWN);
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        xEventGroupSetBits(g_sys_events, SYS_WIFI_UP_BIT);
        xEventGroupClearBits(g_sys_events, SYS_PROVISIONING_BIT);
        xEventGroupSetBits(g_net_events, NET_EVT_GOT_IP);
    } else if (base == RMAKER_COMMON_EVENT && id == RMAKER_MQTT_EVENT_CONNECTED) {
        xEventGroupSetBits(g_sys_events, SYS_CLOUD_UP_BIT);
        xEventGroupSetBits(g_net_events, NET_EVT_MQTT_UP);
    } else if (base == RMAKER_COMMON_EVENT && id == RMAKER_MQTT_EVENT_DISCONNECTED) {
        xEventGroupClearBits(g_sys_events, SYS_CLOUD_UP_BIT);
        xEventGroupSetBits(g_net_events, NET_EVT_MQTT_DOWN);
    }
}

void connectivity_register_events(void)
{
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, net_event_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, net_event_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(RMAKER_COMMON_EVENT, ESP_EVENT_ANY_ID, net_event_handler, NULL));
}

void connectivity_task(void *arg)
{
    bool       link_down = false;
    uint32_t   retry_ms = WIFI_RETRY_MIN_MS;
    TickType_t next_retry = 0;

    while (1) {
        EventBits_t ev = xEventGroupWaitBits(g_net_events, NET_ALL_BITS, pdTRUE, pdFALSE,
                                             pdMS_TO_TICKS(CONN_SUPERVISOR_TICK_MS));
        TickType_t now = xTaskGetTickCount();

        if (ev & NET_EVT_GOT_IP) {
            ESP_LOGI(TAG, "Wi-Fi connected");
            link_down = false;
            retry_ms = WIFI_RETRY_MIN_MS;
            app_show_popup("Wi-Fi connected");
        }
        if (ev & NET_EVT_MQTT_UP) {
            ESP_LOGI(TAG, "RainMaker cloud connected");
            app_show_popup("Cloud connected");
        }
        if (ev & NET_EVT_MQTT_DOWN) ESP_LOGW(TAG, "RainMaker cloud disconnected");
        if ((ev & NET_EVT_WIFI_DOWN) && !link_down &&
            !(xEventGroupGetBits(g_sys_events) & SYS_PROVISIONING_BIT)) {
            ESP_LOGW(TAG, "Wi-Fi lost - recovery started");
            link_down = true;
            next_retry = now + pdMS_TO_TICKS(retry_ms);
            app_show_popup("Wi-Fi lost: retry");
        }

        /* ---- SW1 requests ---- */
        if (ev & NET_REQ_RECONNECT) {
            ESP_LOGI(TAG, "Manual re-handshake requested (SW1)");
            app_show_popup("Re-handshake...");
            esp_wifi_disconnect();                 /* drops Wi-Fi + MQTT session */
            esp_err_t err = esp_wifi_connect();    /* fresh association/handshake */
            if (err != ESP_OK) ESP_LOGW(TAG, "esp_wifi_connect: %s", esp_err_to_name(err));
            link_down = true;
            retry_ms = WIFI_RETRY_MIN_MS;
            next_retry = now + pdMS_TO_TICKS(retry_ms);
        }
        if (ev & NET_REQ_WIFI_RESET) {
            ESP_LOGW(TAG, "Wi-Fi reset requested (SW1 held) - re-provisioning");
            app_show_popup("Wi-Fi reset...");
            esp_rmaker_wifi_reset(0, 2);           /* erase credentials, reboot in 2 s */
        }
        if (ev & NET_REQ_FACTORY_RESET) {
            ESP_LOGW(TAG, "Factory reset requested (SW1 held)");
            app_show_popup("Factory reset...");
            esp_rmaker_factory_reset(0, 2);
        }

        /* ---- automatic recovery with exponential back-off ---- */
        bool wifi_up = xEventGroupGetBits(g_sys_events) & SYS_WIFI_UP_BIT;
        if (link_down && !wifi_up && (int32_t)(now - next_retry) >= 0) {
            ESP_LOGI(TAG, "Reconnect attempt (next in %lu s)", (unsigned long)(retry_ms * 2 / 1000));
            esp_wifi_connect();
            retry_ms = retry_ms * 2 > WIFI_RETRY_MAX_MS ? WIFI_RETRY_MAX_MS : retry_ms * 2;
            next_retry = now + pdMS_TO_TICKS(retry_ms);
        }
    }
}
