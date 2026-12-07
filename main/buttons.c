/*
 * EnviroGuard - push buttons.
 *
 *  SW1 (D10) network button  short: re-handshake | 3-10 s: Wi-Fi reset | >=10 s: factory reset
 *  SW2 (D6)  control button  short: toggle fan   | >= 1.5 s: mute alarm
 *
 * The ISR only notifies button_task (xTaskNotifyFromISR, one bit per
 * button). The task debounces (50 ms), measures how long the button is held
 * and turns that into a request: an event-group bit for the connectivity
 * task, or a command on the control queue.
 */
#include "esp_attr.h"
#include "esp_log.h"
#include "driver/gpio.h"
#include "app_config.h"
#include "app_shared.h"

static const char *TAG = "buttons";

#define NOTIFY_NET_BTN   (1 << 0)
#define NOTIFY_CTRL_BTN  (1 << 1)

static TaskHandle_t s_task;

static void IRAM_ATTR button_isr(void *arg)
{
    BaseType_t woken = pdFALSE;
    xTaskNotifyFromISR(s_task, (uint32_t)(uintptr_t)arg, eSetBits, &woken);
    portYIELD_FROM_ISR(woken);
}

void buttons_init(TaskHandle_t button_task_handle)
{
    s_task = button_task_handle;
    gpio_config_t io = {
        .pin_bit_mask = (1ULL << PIN_BTN_NETWORK) | (1ULL << PIN_BTN_CONTROL),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_NEGEDGE,            /* press */
    };
    gpio_config(&io);
    gpio_install_isr_service(0);
    gpio_isr_handler_add(PIN_BTN_NETWORK, button_isr, (void *)NOTIFY_NET_BTN);
    gpio_isr_handler_add(PIN_BTN_CONTROL, button_isr, (void *)NOTIFY_CTRL_BTN);
}

/* Returns how long the button stays pressed (ms), showing hints on the OLED */
static uint32_t measure_hold(gpio_num_t pin, bool network_button)
{
    uint32_t held = DEBOUNCE_MS;
    bool hint_wifi = false, hint_factory = false, hint_mute = false;
    while (gpio_get_level(pin) == BTN_PRESSED) {
        vTaskDelay(pdMS_TO_TICKS(BTN_POLL_MS));    /* only this task waits */
        held += BTN_POLL_MS;
        if (network_button && !hint_wifi && held >= NET_BTN_WIFI_RESET_MS) {
            app_show_popup("Release: WiFi reset"); hint_wifi = true;
        }
        if (network_button && !hint_factory && held >= NET_BTN_FACTORY_RESET_MS) {
            app_show_popup("Release: factory rst"); hint_factory = true;
        }
        if (!network_button && !hint_mute && held >= CTRL_BTN_LONG_MS) {
            app_show_popup("Release: mute alarm"); hint_mute = true;
        }
    }
    return held;
}

void button_task(void *arg)
{
    uint32_t which;
    while (1) {
        xTaskNotifyWait(0, UINT32_MAX, &which, portMAX_DELAY);
        vTaskDelay(pdMS_TO_TICKS(DEBOUNCE_MS));    /* debounce */

        if ((which & NOTIFY_NET_BTN) && gpio_get_level(PIN_BTN_NETWORK) == BTN_PRESSED) {
            uint32_t held = measure_hold(PIN_BTN_NETWORK, true);
            EventBits_t req = held >= NET_BTN_FACTORY_RESET_MS ? NET_REQ_FACTORY_RESET
                            : held >= NET_BTN_WIFI_RESET_MS    ? NET_REQ_WIFI_RESET
                            :                                    NET_REQ_RECONNECT;
            ESP_LOGI(TAG, "SW1 held %lu ms", (unsigned long)held);
            xEventGroupSetBits(g_net_events, req);
        }

        if ((which & NOTIFY_CTRL_BTN) && gpio_get_level(PIN_BTN_CONTROL) == BTN_PRESSED) {
            uint32_t held = measure_hold(PIN_BTN_CONTROL, false);
            control_cmd_t cmd = {
                .type = held >= CTRL_BTN_LONG_MS ? CMD_ALARM_MUTE : CMD_FAN_TOGGLE,
                .value = true, .source = SRC_LOCAL_BUTTON,
            };
            ESP_LOGI(TAG, "SW2 held %lu ms", (unsigned long)held);
            xQueueSend(g_control_q, &cmd, 0);
        }
        ulTaskNotifyValueClear(NULL, UINT32_MAX);  /* ignore bounces during the hold */
    }
}
