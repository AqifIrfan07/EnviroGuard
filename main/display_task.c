/*
 * EnviroGuard - OLED display task (0.91" SSD1306, 21 chars x 4 lines).
 *
 * Only this task talks to the OLED, so no OLED mutex is needed: other tasks
 * update g_state (under g_state_mutex) or post a pop-up with app_show_popup()
 * and notify this task. It also redraws once per second.
 *
 *   line 0  T 28.0°C  H 70%
 *   line 1  WiFi OK  Cloud OK   (or provisioning name during set-up)
 *   line 2  Fan ON  Light OFF
 *   line 3  status / ALARM / OTA / pop-up message
 */
#include <stdio.h>
#include <string.h>
#include "ssd1306.h"
#include "app_config.h"
#include "app_shared.h"

void display_task(void *arg)
{
    char line[48];
    app_state_t st;

    /* splash screen with the firmware version (shows OTA results) */
    oled_clear();
    oled_print_line(0, "EnviroGuard");
    snprintf(line, sizeof line, "FW %s", rmaker_firmware_version());
    oled_print_line(1, line);
    oled_print_line(3, "Starting...");
    oled_show();
    vTaskDelay(pdMS_TO_TICKS(DISPLAY_MSG_MS));

    while (1) {
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(DISPLAY_REFRESH_MS));

        xSemaphoreTake(g_state_mutex, portMAX_DELAY);
        st = g_state;
        xSemaphoreGive(g_state_mutex);
        EventBits_t b = xEventGroupGetBits(g_sys_events);
        bool popup = st.popup[0] && (int32_t)(st.popup_until - xTaskGetTickCount()) > 0;

        oled_clear();

        if (st.sensor_ok)
            snprintf(line, sizeof line, "T %.1f" OLED_DEG "C  H %.0f%%", st.temperature_c, st.humidity_pct);
        else
            snprintf(line, sizeof line, "T --.-" OLED_DEG "C  H --%%");
        oled_print_line(0, line);

        if ((b & SYS_PROVISIONING_BIT) && !(b & SYS_WIFI_UP_BIT))
            snprintf(line, sizeof line, "Setup %s", st.prov_name[0] ? st.prov_name : "via app");
        else
            snprintf(line, sizeof line, "WiFi %s  Cloud %s",
                     (b & SYS_WIFI_UP_BIT) ? "OK" : "--", (b & SYS_CLOUD_UP_BIT) ? "OK" : "--");
        oled_print_line(1, line);

        snprintf(line, sizeof line, "Fan %s  Light %s", st.fan_on ? "ON" : "OFF", st.light_on ? "ON" : "OFF");
        oled_print_line(2, line);

        if (popup)
            oled_print_line(3, st.popup);
        else if (b & SYS_OTA_ACTIVE_BIT)
            oled_print_line(3, "OTA updating...");
        else if (b & (SYS_ALARM_AUTO_BIT | SYS_ALARM_MANUAL_BIT)) {
            snprintf(line, sizeof line, "ALARM! %s%s", st.status,
                     (b & SYS_ALARM_MUTED_BIT) ? " (mute)" : "");
            oled_print_line(3, line);
        } else
            oled_print_line(3, st.status);

        oled_show();
    }
}
