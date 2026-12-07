/*
 * EnviroGuard - Task 4: Voice Assistant / App Control Task
 *
 * Every remote command - from the RainMaker app, a schedule, or a voice
 * assistant ("Hey Google, turn on the fan", "Alexa, turn off the light") -
 * reaches the device as a RainMaker parameter write. The write callback only
 * queues a control_cmd_t; this task performs the action, reports the new
 * state back to the cloud (so the app and the voice assistant stay in sync)
 * and shows it on the OLED. Local button commands use the same queue.
 *
 * buzzer_task plays the siren pattern while SYS_SIREN_BIT is set.
 */
#include <stdio.h>
#include "esp_log.h"
#include "app_config.h"
#include "app_shared.h"

static const char *TAG = "control";

static const char *src_name(cmd_source_t s)
{
    switch (s) {
    case SRC_VOICE_OR_APP: return "app/voice";
    case SRC_LOCAL_BUTTON: return "button";
    case SRC_SCHEDULE:     return "schedule";
    default:               return "cloud";
    }
}

/* Siren = alarm switched on manually, or automatic alarm that is not muted.
 * The red LED shows any active alarm, even when the sound is muted. */
void alarm_update_siren(void)
{
    EventBits_t b = xEventGroupGetBits(g_sys_events);
    bool manual = b & SYS_ALARM_MANUAL_BIT;
    bool autom  = b & SYS_ALARM_AUTO_BIT;
    bool muted  = b & SYS_ALARM_MUTED_BIT;

    if (manual || (autom && !muted)) xEventGroupSetBits(g_sys_events, SYS_SIREN_BIT);
    else                             xEventGroupClearBits(g_sys_events, SYS_SIREN_BIT);
    actuator_set_alarm_led(manual || autom);
}

void control_task(void *arg)
{
    control_cmd_t cmd;
    char msg[24];

    while (1) {
        xQueueReceive(g_control_q, &cmd, portMAX_DELAY);

        switch (cmd.type) {
        case CMD_FAN_TOGGLE:
            xSemaphoreTake(g_state_mutex, portMAX_DELAY);
            cmd.value = !g_state.fan_on;
            xSemaphoreGive(g_state_mutex);
            /* fall through */
        case CMD_FAN_SET:
            xSemaphoreTake(g_state_mutex, portMAX_DELAY);
            g_state.fan_on = cmd.value;
            xSemaphoreGive(g_state_mutex);
            actuator_set_fan(cmd.value);
            rmaker_report_power(CMD_FAN_SET, cmd.value);
            snprintf(msg, sizeof msg, "Fan %s", cmd.value ? "ON" : "OFF");
            break;

        case CMD_LIGHT_SET:
            xSemaphoreTake(g_state_mutex, portMAX_DELAY);
            g_state.light_on = cmd.value;
            xSemaphoreGive(g_state_mutex);
            actuator_set_light(cmd.value);
            rmaker_report_power(CMD_LIGHT_SET, cmd.value);
            snprintf(msg, sizeof msg, "Light %s", cmd.value ? "ON" : "OFF");
            break;

        case CMD_ALARM_SET:
            if (cmd.value) {                               /* siren on (manual) */
                xEventGroupSetBits(g_sys_events, SYS_ALARM_MANUAL_BIT);
                xEventGroupClearBits(g_sys_events, SYS_ALARM_MUTED_BIT);
            } else {                                       /* "turn off the alarm" */
                xEventGroupClearBits(g_sys_events, SYS_ALARM_MANUAL_BIT);
                if (xEventGroupGetBits(g_sys_events) & SYS_ALARM_AUTO_BIT)
                    xEventGroupSetBits(g_sys_events, SYS_ALARM_MUTED_BIT);  /* also silences auto alarm */
            }
            alarm_update_siren();
            rmaker_report_power(CMD_ALARM_SET, cmd.value);
            snprintf(msg, sizeof msg, "Alarm %s", cmd.value ? "ON" : "OFF");
            break;

        case CMD_ALARM_MUTE:
            if (xEventGroupGetBits(g_sys_events) & SYS_ALARM_AUTO_BIT) {
                xEventGroupSetBits(g_sys_events, SYS_ALARM_MUTED_BIT);
            }
            xEventGroupClearBits(g_sys_events, SYS_ALARM_MANUAL_BIT);
            alarm_update_siren();
            rmaker_report_power(CMD_ALARM_SET, false);
            snprintf(msg, sizeof msg, "Alarm muted");
            break;

        default:
            continue;
        }
        ESP_LOGI(TAG, "%s (from %s)", msg, src_name(cmd.source));
        app_show_popup(msg);
    }
}

/* Siren pattern while SYS_SIREN_BIT is set; sleeps (no CPU use) otherwise */
void buzzer_task(void *arg)
{
    while (1) {
        xEventGroupWaitBits(g_sys_events, SYS_SIREN_BIT, pdFALSE, pdTRUE, portMAX_DELAY);
        buzzer_tone(true);
        vTaskDelay(pdMS_TO_TICKS(BUZZER_ON_MS));
        buzzer_tone(false);
        vTaskDelay(pdMS_TO_TICKS(BUZZER_OFF_MS));
    }
}
