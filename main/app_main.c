/*
 * EnviroGuard - Smart Environmental Data Logger
 * EGB 4143 Real-Time Embedded Systems - Project (Sept 2026)
 * Board: Seeed Studio XIAO ESP32-C3, ESP-IDF + FreeRTOS + ESP RainMaker
 *
 * app_main.c - creates the FreeRTOS objects and tasks, builds the RainMaker
 * node (devices, OTA, schedules, Insights) and starts network provisioning.
 *
 *  Task            Prio  Role (brief "Task" column)
 *  button_task       7   SW1 Wi-Fi reset / re-handshake, SW2 local control
 *  alert_task        6   Task 3: decides when a push notification is sent
 *  control_task      6   Task 4: executes app / voice-assistant commands
 *  sensor_task       5   Task 1: periodic DHT11 reading (timer driven)
 *  connectivity_task 5   Wi-Fi/cloud recovery, event driven, non-blocking
 *  cloud_task        4   Task 2: reports data to RainMaker
 *  ota_task          4   Task 5: follows RainMaker OTA events
 *  buzzer_task       3   alarm siren pattern
 *  display_task      2   OLED (only this task touches the OLED)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/timers.h"
#include "esp_log.h"
#include "esp_event.h"
#include "nvs_flash.h"

#include "esp_rmaker_core.h"
#include "esp_rmaker_ota.h"
#include "esp_rmaker_schedule.h"
#include "esp_rmaker_scenes.h"
#include "esp_rmaker_utils.h"
#include "esp_rmaker_common_events.h"
#include "app_network.h"
#include "app_insights.h"

#include "app_config.h"
#include "app_shared.h"
#include "ssd1306.h"

#ifndef EG_EXTRA_SERVICES
#define EG_EXTRA_SERVICES 1
#endif

static const char *TAG = "app_main";

/* ---------------- RTOS objects shared by the tasks ---------------- */
EventGroupHandle_t g_sys_events;
EventGroupHandle_t g_net_events;
QueueHandle_t      g_cloud_sample_q;
QueueHandle_t      g_alert_sample_q;
QueueHandle_t      g_control_q;
QueueHandle_t      g_ota_q;
SemaphoreHandle_t  g_state_mutex;
app_state_t        g_state;
TaskHandle_t       g_sensor_task;
TaskHandle_t       g_display_task;

static TimerHandle_t s_sensor_timer;

void app_show_popup(const char *msg)
{
    xSemaphoreTake(g_state_mutex, portMAX_DELAY);
    strlcpy(g_state.popup, msg, sizeof g_state.popup);
    g_state.popup_until = xTaskGetTickCount() + pdMS_TO_TICKS(DISPLAY_MSG_MS);
    xSemaphoreGive(g_state_mutex);
    if (g_display_task) xTaskNotifyGive(g_display_task);     /* redraw now */
}

/* Software timer: wakes the sensor task every SENSOR_PERIOD_MS.
 * The sensor task itself never sleeps on a fixed delay - it is event driven. */
static void sensor_timer_cb(TimerHandle_t t)
{
    xTaskNotifyGive(g_sensor_task);
}

/* Provisioning information from the RainMaker network helper (for the OLED) */
static void app_network_event_handler(void *arg, esp_event_base_t base,
                                      int32_t id, void *data)
{
    if (id == APP_NETWORK_EVENT_QR_DISPLAY && data) {
        /* payload: {"ver":"v1","name":"PROV_xxxxxx","pop":"...","transport":"ble"} */
        const char *p = strstr((const char *)data, "\"name\":\"");
        xSemaphoreTake(g_state_mutex, portMAX_DELAY);
        if (p) {
            p += strlen("\"name\":\"");
            size_t n = strcspn(p, "\"");
            if (n >= sizeof g_state.prov_name) n = sizeof g_state.prov_name - 1;
            memcpy(g_state.prov_name, p, n);
            g_state.prov_name[n] = '\0';
        }
        xSemaphoreGive(g_state_mutex);
        xEventGroupSetBits(g_sys_events, SYS_PROVISIONING_BIT);
        ESP_LOGI(TAG, "Provisioning started - scan the QR code in the RainMaker app");
    } else if (id == APP_NETWORK_EVENT_PROV_TIMEOUT) {
        ESP_LOGW(TAG, "Provisioning timed out - press SW1 to restart it");
        app_show_popup("Prov timeout: SW1");
    }
}

static void create_rtos_objects(void)
{
    g_sys_events     = xEventGroupCreate();
    g_net_events     = xEventGroupCreate();
    g_cloud_sample_q = xQueueCreate(1, sizeof(sensor_sample_t));      /* mailbox */
    g_alert_sample_q = xQueueCreate(ALERT_QUEUE_LEN, sizeof(sensor_sample_t));
    g_control_q      = xQueueCreate(CONTROL_QUEUE_LEN, sizeof(control_cmd_t));
    g_ota_q          = xQueueCreate(OTA_QUEUE_LEN, sizeof(ota_evt_t));
    g_state_mutex    = xSemaphoreCreateMutex();
    configASSERT(g_sys_events && g_net_events && g_cloud_sample_q && g_alert_sample_q &&
                 g_control_q && g_ota_q && g_state_mutex);

    g_state.temp_high_c    = TEMP_HIGH_DEFAULT_C;
    g_state.hum_high_pct   = HUM_HIGH_DEFAULT_PCT;
    g_state.alerts_enabled = true;
    strlcpy(g_state.status, "Starting", sizeof g_state.status);
}

static void create_tasks(void)
{
    TaskHandle_t button_handle;
    xTaskCreate(display_task,      "display",  STACK_DISPLAY,      NULL, PRIO_DISPLAY,      &g_display_task);
    xTaskCreate(sensor_task,       "sensor",   STACK_SENSOR,       NULL, PRIO_SENSOR,       &g_sensor_task);
    xTaskCreate(cloud_task,        "cloud",    STACK_CLOUD,        NULL, PRIO_CLOUD,        NULL);
    xTaskCreate(alert_task,        "alert",    STACK_ALERT,        NULL, PRIO_ALERT,        NULL);
    xTaskCreate(control_task,      "control",  STACK_CONTROL,      NULL, PRIO_CONTROL,      NULL);
    xTaskCreate(ota_task,          "ota",      STACK_OTA,          NULL, PRIO_OTA,          NULL);
    xTaskCreate(connectivity_task, "conn",     STACK_CONNECTIVITY, NULL, PRIO_CONNECTIVITY, NULL);
    xTaskCreate(buzzer_task,       "buzzer",   STACK_BUZZER,       NULL, PRIO_BUZZER,       NULL);
    xTaskCreate(button_task,       "buttons",  STACK_BUTTON,       NULL, PRIO_BUTTON,       &button_handle);
    buttons_init(button_handle);

    s_sensor_timer = xTimerCreate("sensor_tmr", pdMS_TO_TICKS(SENSOR_PERIOD_MS),
                                  pdTRUE, NULL, sensor_timer_cb);
    xTimerStart(s_sensor_timer, 0);
}

void app_main(void)
{
    /* 1. Non-volatile storage holds Wi-Fi credentials and RainMaker keys,
     *    which is what lets the device reconnect by itself after a power cut. */
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    /* 2. Local hardware and RTOS objects; tasks start working straight away,
     *    so sensing, the OLED and the buttons work even with no network. */
    create_rtos_objects();
    actuators_init();
    if (oled_init(PIN_OLED_SDA, PIN_OLED_SCL, OLED_I2C_ADDR) != ESP_OK)
        ESP_LOGW(TAG, "OLED not found - continuing without display");
    create_tasks();
    connectivity_register_events();
    ota_register_events();
    ESP_ERROR_CHECK(esp_event_handler_register(APP_NETWORK_EVENT, ESP_EVENT_ANY_ID,
                                               app_network_event_handler, NULL));

    /* 3. Network helper (Wi-Fi + BLE provisioning) must be initialised
     *    before the RainMaker node. */
    app_network_init();

    esp_rmaker_config_t rainmaker_cfg = { .enable_time_sync = false };
    esp_rmaker_node_t *node = esp_rmaker_node_init(&rainmaker_cfg, "EnviroGuard", "Environmental Logger");
    if (!node) {
        ESP_LOGE(TAG, "RainMaker node init failed - rebooting");
        vTaskDelay(pdMS_TO_TICKS(5000));
        abort();
    }

    /* 4. Devices and parameters seen in the RainMaker app and by voice assistants */
    ESP_ERROR_CHECK(rmaker_model_create(node));

    /* 5. Cloud services */
    esp_rmaker_ota_enable_default();          /* OTA firmware updates            */
#if EG_EXTRA_SERVICES
    /* Optional extras (not required by the brief): set EG_EXTRA_SERVICES to 0
     * to build a minimal node with only devices + OTA + Insights. */
    esp_rmaker_timezone_service_enable();     /* local time for schedules        */
    esp_rmaker_schedule_enable();             /* e.g. fan on at 9 pm             */
    esp_rmaker_scenes_enable();               /* e.g. "Night" scene              */
    esp_rmaker_system_serv_config_t sys_cfg = {
        .flags = SYSTEM_SERV_FLAGS_ALL,       /* reboot / Wi-Fi reset / factory reset from the app */
        .reboot_seconds = 2, .reset_seconds = 2, .reset_reboot_seconds = 2,
    };
    esp_rmaker_system_service_enable(&sys_cfg);
#endif
    app_insights_enable();                    /* ESP Insights dashboard          */

    esp_rmaker_start();

    /* 6. Connect to Wi-Fi. With stored credentials this connects at once
     *    (also after a power outage); otherwise BLE provisioning starts and
     *    the QR code is printed on the serial monitor. */
    err = app_network_start(POP_TYPE_RANDOM);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Network start failed (%s)", esp_err_to_name(err));
        app_show_popup("Network start error");
    }
    ESP_LOGI(TAG, "EnviroGuard %s running", rmaker_firmware_version());
}
