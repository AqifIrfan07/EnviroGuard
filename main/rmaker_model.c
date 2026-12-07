/*
 * EnviroGuard - RainMaker data model.
 *
 * Devices (all appear in the RainMaker app; standard types are understood by
 * Google Assistant and Amazon Alexa once the account is linked):
 *
 *  Device          Type                       Parameters
 *  Climate Sensor  esp.device.temperature-    Temperature (primary), Humidity, Status,
 *                  sensor                     High Temp Limit, High Humidity Limit, Alerts
 *  Fan             esp.device.fan             Power  -> green LED  ("Hey Google, turn on the fan")
 *  Light           esp.device.lightbulb       Power  -> yellow LED ("Alexa, turn off the light")
 *  Alarm           esp.device.switch          Power  -> red LED + buzzer siren
 *
 * The write callback runs in the RainMaker work queue. It does no hardware
 * work itself: it validates the request and posts a command to control_task
 * (thresholds are simply stored), so the cloud stack is never held up.
 */
#include <string.h>
#include "esp_log.h"
#include "esp_app_desc.h"
#include "esp_rmaker_core.h"
#include "esp_rmaker_standard_types.h"
#include "esp_rmaker_standard_params.h"
#include "esp_rmaker_standard_devices.h"

#include "app_config.h"
#include "app_shared.h"

static const char *TAG = "rmaker_model";

static esp_rmaker_device_t *s_climate, *s_fan, *s_light, *s_alarm;
static esp_rmaker_param_t  *s_temp_param, *s_hum_param, *s_status_param;
static esp_rmaker_param_t  *s_temp_limit_param, *s_hum_limit_param, *s_alerts_param;
static esp_rmaker_param_t  *s_fan_power, *s_light_power, *s_alarm_power;

const char *rmaker_firmware_version(void)
{
    return esp_app_get_description()->version;
}

static cmd_source_t source_of(const esp_rmaker_write_ctx_t *ctx)
{
    if (!ctx) return SRC_CLOUD;
    switch (ctx->src) {
    case ESP_RMAKER_REQ_SRC_SCHEDULE: return SRC_SCHEDULE;
    case ESP_RMAKER_REQ_SRC_CLOUD:    return SRC_VOICE_OR_APP;   /* app and voice both arrive via cloud */
    default:                          return SRC_CLOUD;
    }
}

static esp_err_t write_cb(const esp_rmaker_device_t *device, const esp_rmaker_param_t *param,
                          const esp_rmaker_param_val_t val, void *priv_data,
                          esp_rmaker_write_ctx_t *ctx)
{
    const char *pname = esp_rmaker_param_get_name(param);
    ESP_LOGI(TAG, "Write from %s: %s.%s", ctx ? esp_rmaker_device_cb_src_to_str(ctx->src) : "?",
             esp_rmaker_device_get_name(device), pname);

    /* ---- actuators: hand over to control_task (Task 4) ---- */
    if (strcmp(pname, ESP_RMAKER_DEF_POWER_NAME) == 0) {
        control_cmd_t cmd = { .value = val.val.b, .source = source_of(ctx) };
        if (device == s_fan)        cmd.type = CMD_FAN_SET;
        else if (device == s_light) cmd.type = CMD_LIGHT_SET;
        else if (device == s_alarm) cmd.type = CMD_ALARM_SET;
        else return ESP_ERR_INVALID_ARG;
        if (xQueueSend(g_control_q, &cmd, 0) != pdPASS) {
            ESP_LOGW(TAG, "Control queue full - command dropped");
            return ESP_FAIL;
        }
        return ESP_OK;              /* control_task reports the new state back */
    }

    /* ---- settings on the Climate Sensor device ---- */
    xSemaphoreTake(g_state_mutex, portMAX_DELAY);
    if (param == s_temp_limit_param)      g_state.temp_high_c   = val.val.i;
    else if (param == s_hum_limit_param)  g_state.hum_high_pct  = val.val.i;
    else if (param == s_alerts_param)     g_state.alerts_enabled = val.val.b;
    xSemaphoreGive(g_state_mutex);

    esp_rmaker_param_update_and_report(param, val);   /* confirm to the app */
    return ESP_OK;
}

static esp_rmaker_param_t *slider(const char *name, int def, int min, int max)
{
    esp_rmaker_param_t *p = esp_rmaker_param_create(name, NULL, esp_rmaker_int(def),
                                                    PROP_FLAG_READ | PROP_FLAG_WRITE);
    esp_rmaker_param_add_ui_type(p, ESP_RMAKER_UI_SLIDER);
    esp_rmaker_param_add_bounds(p, esp_rmaker_int(min), esp_rmaker_int(max), esp_rmaker_int(1));
    return p;
}

esp_err_t rmaker_model_create(esp_rmaker_node_t *node)
{
    /* ---- Climate Sensor (standard temperature sensor + extra params) ---- */
    /* Built by hand instead of esp_rmaker_temp_sensor_device_create(): the
     * standard helper marks Temperature as TIME_SERIES, which publishes to the
     * node/<id>/tsdata topic. The broker rejects that topic for this node and
     * drops the MQTT connection, so Temperature is a plain read-only param. */
    s_climate = esp_rmaker_device_create("Climate Sensor", ESP_RMAKER_DEVICE_TEMP_SENSOR, NULL);
    esp_rmaker_device_add_param(s_climate,
        esp_rmaker_name_param_create(ESP_RMAKER_DEF_NAME_PARAM, "Climate Sensor"));
    s_temp_param = esp_rmaker_param_create(ESP_RMAKER_DEF_TEMPERATURE_NAME, ESP_RMAKER_PARAM_TEMPERATURE,
                                           esp_rmaker_float(0.0f), PROP_FLAG_READ);
    esp_rmaker_device_add_param(s_climate, s_temp_param);
    esp_rmaker_device_assign_primary_param(s_climate, s_temp_param);

    s_hum_param = esp_rmaker_param_create("Humidity", "esp.param.humidity",
                                          esp_rmaker_float(0.0f), PROP_FLAG_READ);
    esp_rmaker_device_add_param(s_climate, s_hum_param);

    s_status_param = esp_rmaker_param_create("Status", "esp.param.status",
                                             esp_rmaker_str("Starting"), PROP_FLAG_READ);
    esp_rmaker_device_add_param(s_climate, s_status_param);

    s_temp_limit_param = slider("High Temp Limit", TEMP_HIGH_DEFAULT_C, TEMP_HIGH_MIN_C, TEMP_HIGH_MAX_C);
    s_hum_limit_param  = slider("High Humidity Limit", HUM_HIGH_DEFAULT_PCT, HUM_HIGH_MIN_PCT, HUM_HIGH_MAX_PCT);
    esp_rmaker_device_add_param(s_climate, s_temp_limit_param);
    esp_rmaker_device_add_param(s_climate, s_hum_limit_param);

    s_alerts_param = esp_rmaker_param_create("Alerts", NULL, esp_rmaker_bool(true),
                                             PROP_FLAG_READ | PROP_FLAG_WRITE);
    esp_rmaker_param_add_ui_type(s_alerts_param, ESP_RMAKER_UI_TOGGLE);
    esp_rmaker_device_add_param(s_climate, s_alerts_param);
    esp_rmaker_device_add_cb(s_climate, write_cb, NULL);

    /* ---- Actuators (standard devices -> voice-assistant friendly) ---- */
    s_fan   = esp_rmaker_fan_device_create("Fan", NULL, false);
    s_light = esp_rmaker_lightbulb_device_create("Light", NULL, false);
    s_alarm = esp_rmaker_switch_device_create("Alarm", NULL, false);
    esp_rmaker_device_add_cb(s_fan, write_cb, NULL);
    esp_rmaker_device_add_cb(s_light, write_cb, NULL);
    esp_rmaker_device_add_cb(s_alarm, write_cb, NULL);
    s_fan_power   = esp_rmaker_device_get_param_by_name(s_fan,   ESP_RMAKER_DEF_POWER_NAME);
    s_light_power = esp_rmaker_device_get_param_by_name(s_light, ESP_RMAKER_DEF_POWER_NAME);
    s_alarm_power = esp_rmaker_device_get_param_by_name(s_alarm, ESP_RMAKER_DEF_POWER_NAME);

    if (!s_climate || !s_fan || !s_light || !s_alarm || !s_temp_param ||
        !s_fan_power || !s_light_power || !s_alarm_power) {
        ESP_LOGE(TAG, "Failed to create RainMaker devices");
        return ESP_FAIL;
    }

    esp_rmaker_node_add_device(node, s_climate);
    esp_rmaker_node_add_device(node, s_fan);
    esp_rmaker_node_add_device(node, s_light);
    esp_rmaker_node_add_device(node, s_alarm);
    return ESP_OK;
}

/* Called by cloud_task (Task 2) */
void rmaker_report_climate(const sensor_sample_t *s, const char *status)
{
    if (!s_temp_param) return;                       /* model not created yet */
    if (s->valid) {
        esp_rmaker_param_update_and_report(s_temp_param, esp_rmaker_float(s->temperature_c));
        esp_rmaker_param_update_and_report(s_hum_param,  esp_rmaker_float(s->humidity_pct));
    }
    esp_rmaker_param_update_and_report(s_status_param, esp_rmaker_str(status));
}

/* Called by control_task after it has switched an actuator */
void rmaker_report_power(control_cmd_type_t which, bool on)
{
    esp_rmaker_param_t *p = NULL;
    if (which == CMD_FAN_SET || which == CMD_FAN_TOGGLE) p = s_fan_power;
    else if (which == CMD_LIGHT_SET)                     p = s_light_power;
    else if (which == CMD_ALARM_SET)                     p = s_alarm_power;
    if (p) esp_rmaker_param_update_and_report(p, esp_rmaker_bool(on));
}
