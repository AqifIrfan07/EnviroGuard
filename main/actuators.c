/*
 * EnviroGuard - LEDs and passive buzzer.
 * The kit buzzer is passive (it only clicks on DC), so it is driven with a
 * square wave from the LEDC PWM peripheral.
 */
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "app_config.h"
#include "app_shared.h"

#define BUZZ_MODE     LEDC_LOW_SPEED_MODE
#define BUZZ_TIMER    LEDC_TIMER_0
#define BUZZ_CHANNEL  LEDC_CHANNEL_0
#define BUZZ_DUTY_ON  512                 /* 50 % of 10-bit range */

void actuators_init(void)
{
    const gpio_num_t leds[] = { PIN_LED_FAN, PIN_LED_LIGHT, PIN_LED_ALARM };
    for (int i = 0; i < 3; i++) {
        gpio_reset_pin(leds[i]);
        gpio_set_direction(leds[i], GPIO_MODE_OUTPUT);
        gpio_set_level(leds[i], LED_OFF);
    }

    ledc_timer_config_t t = {
        .speed_mode = BUZZ_MODE, .duty_resolution = LEDC_TIMER_10_BIT,
        .timer_num = BUZZ_TIMER, .freq_hz = BUZZER_TONE_HZ, .clk_cfg = LEDC_AUTO_CLK,
    };
    ledc_timer_config(&t);
    ledc_channel_config_t c = {
        .gpio_num = PIN_BUZZER, .speed_mode = BUZZ_MODE, .channel = BUZZ_CHANNEL,
        .timer_sel = BUZZ_TIMER, .duty = 0, .hpoint = 0,
    };
    ledc_channel_config(&c);
}

void actuator_set_fan(bool on)       { gpio_set_level(PIN_LED_FAN,   on ? LED_ON : LED_OFF); }
void actuator_set_light(bool on)     { gpio_set_level(PIN_LED_LIGHT, on ? LED_ON : LED_OFF); }
void actuator_set_alarm_led(bool on) { gpio_set_level(PIN_LED_ALARM, on ? LED_ON : LED_OFF); }

void buzzer_tone(bool on)
{
    ledc_set_duty(BUZZ_MODE, BUZZ_CHANNEL, on ? BUZZ_DUTY_ON : 0);
    ledc_update_duty(BUZZ_MODE, BUZZ_CHANNEL);
}
