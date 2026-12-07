/*
 * EnviroGuard - shared RTOS objects, data types and task entry points.
 *
 * Inter-task communication overview
 * ---------------------------------
 *  sensor_task  --(queue, overwrite)--> cloud_task        latest sample (mailbox)
 *  sensor_task  --(queue)-------------> alert_task        every sample, in order
 *  RainMaker write callback / buttons --(queue)--> control_task   commands
 *  RainMaker OTA events --(queue)-----> ota_task
 *  Wi-Fi / IP / MQTT events, SW1 ----> g_net_events (event group) -> connectivity_task
 *  g_sys_events (event group) : WIFI_UP, CLOUD_UP, ALARM, MUTE, OTA bits read by all
 *  g_state_mutex (mutex)      : protects g_state (read by display_task)
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/event_groups.h"
#include "esp_rmaker_core.h"

/* ---------------- g_sys_events: system state bits ---------------- */
#define SYS_WIFI_UP_BIT        (1 << 0)
#define SYS_CLOUD_UP_BIT       (1 << 1)
#define SYS_ALARM_AUTO_BIT     (1 << 2)   /* threshold exceeded              */
#define SYS_ALARM_MANUAL_BIT   (1 << 3)   /* "Alarm" switched on by app/voice */
#define SYS_ALARM_MUTED_BIT    (1 << 4)   /* user silenced the auto alarm    */
#define SYS_OTA_ACTIVE_BIT     (1 << 5)
#define SYS_PROVISIONING_BIT   (1 << 6)
#define SYS_SIREN_BIT          (1 << 7)   /* buzzer should sound (derived)  */

/* ---------------- g_net_events: connectivity task inputs ---------------- */
#define NET_EVT_WIFI_DOWN      (1 << 0)
#define NET_EVT_GOT_IP         (1 << 1)
#define NET_EVT_MQTT_UP        (1 << 2)
#define NET_EVT_MQTT_DOWN      (1 << 3)
#define NET_REQ_RECONNECT      (1 << 4)   /* SW1 short press: re-handshake   */
#define NET_REQ_WIFI_RESET     (1 << 5)   /* SW1 hold 3-10 s: re-provision   */
#define NET_REQ_FACTORY_RESET  (1 << 6)   /* SW1 hold >= 10 s                */
#define NET_ALL_BITS           0x7F

/* ---------------- data types ---------------- */
typedef struct {
    float    temperature_c;
    float    humidity_pct;
    bool     valid;                       /* false = sensor read failed      */
    uint32_t seq;
} sensor_sample_t;

typedef enum {
    CMD_FAN_SET,          /* value: 0/1 */
    CMD_LIGHT_SET,
    CMD_ALARM_SET,        /* manual siren on/off */
    CMD_FAN_TOGGLE,       /* local button        */
    CMD_ALARM_MUTE,       /* silence auto alarm  */
} control_cmd_type_t;

typedef enum { SRC_CLOUD, SRC_VOICE_OR_APP, SRC_LOCAL_BUTTON, SRC_SCHEDULE } cmd_source_t;

typedef struct {
    control_cmd_type_t type;
    bool               value;
    cmd_source_t       source;
} control_cmd_t;

typedef enum {
    OTA_EVT_STARTING, OTA_EVT_PROGRESS, OTA_EVT_SUCCESS, OTA_EVT_FAILED,
    OTA_EVT_REJECTED, OTA_EVT_REBOOT,
} ota_evt_type_t;

typedef struct {
    ota_evt_type_t type;
    char           info[48];
} ota_evt_t;

/* Shared application state (protect with g_state_mutex) */
typedef struct {
    float    temperature_c;
    float    humidity_pct;
    bool     sensor_ok;
    bool     fan_on;
    bool     light_on;
    int      temp_high_c;
    int      hum_high_pct;
    bool     alerts_enabled;
    char     status[24];                  /* "Comfortable", "Hot", ...        */
    char     popup[24];                   /* temporary OLED message           */
    TickType_t popup_until;
    char     prov_name[20];               /* BLE provisioning name, if any    */
} app_state_t;

/* ---------------- RTOS objects (created in app_main.c) ---------------- */
extern EventGroupHandle_t g_sys_events;
extern EventGroupHandle_t g_net_events;
extern QueueHandle_t      g_cloud_sample_q;   /* length 1, xQueueOverwrite */
extern QueueHandle_t      g_alert_sample_q;
extern QueueHandle_t      g_control_q;
extern QueueHandle_t      g_ota_q;
extern SemaphoreHandle_t  g_state_mutex;
extern app_state_t        g_state;
extern TaskHandle_t       g_sensor_task;
extern TaskHandle_t       g_display_task;

/* ---------------- helpers ---------------- */
void app_show_popup(const char *msg);         /* thread-safe OLED pop-up line */

/* ---------------- RainMaker model (rmaker_model.c) ---------------- */
esp_err_t rmaker_model_create(esp_rmaker_node_t *node);
void      rmaker_report_climate(const sensor_sample_t *s, const char *status);
void      rmaker_report_power(control_cmd_type_t which, bool on);
const char *rmaker_firmware_version(void);

/* ---------------- actuators (actuators.c) ---------------- */
void actuators_init(void);
void actuator_set_fan(bool on);
void actuator_set_light(bool on);
void actuator_set_alarm_led(bool on);
void buzzer_tone(bool on);
void alarm_update_siren(void);              /* recompute SIREN bit + red LED */

/* ---------------- task entry points ---------------- */
void sensor_task(void *arg);
void cloud_task(void *arg);
void alert_task(void *arg);
void control_task(void *arg);
void ota_task(void *arg);
void connectivity_task(void *arg);
void button_task(void *arg);
void buzzer_task(void *arg);
void display_task(void *arg);

void connectivity_register_events(void);
void ota_register_events(void);
void buttons_init(TaskHandle_t button_task_handle);
