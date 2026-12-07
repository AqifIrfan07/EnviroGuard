/*
 * EnviroGuard - Smart Environmental Data Logger
 * EGB 4143 Real-Time Embedded Systems - Project (Sept 2026)
 *
 * app_config.h - every pin, threshold, timing and RTOS setting in one place
 * (named constants, no magic numbers in the source files).
 */
#pragma once

#include "driver/gpio.h"

/* ------------------------------------------------------------------------
 * Pin map - Seeed Studio XIAO ESP32-C3 (same wiring as Practical Tasks 2)
 * ------------------------------------------------------------------------
 *  XIAO | GPIO   | Part
 *  D0   | GPIO2  | DHT11 data (10 k pull-up to 3V3 keeps strapping pin HIGH)
 *  D1   | GPIO3  | Green LED  - "Fan"   (GPIO -> 330 R -> LED -> GND)
 *  D2   | GPIO4  | Yellow LED - "Light" (GPIO -> 330 R -> LED -> GND)
 *  D3   | GPIO5  | Red LED    - alarm indicator
 *  D4   | GPIO6  | OLED SDA (0.91" SSD1306 128x32)
 *  D5   | GPIO7  | OLED SCL
 *  D6   | GPIO21 | SW2 "Local control" button to GND
 *  D7   | GPIO20 | Passive buzzer (+), (-) to GND
 *  D10  | GPIO10 | SW1 "Wi-Fi reset / re-handshake" button to GND
 */
#define PIN_DHT             GPIO_NUM_2
#define PIN_LED_FAN         GPIO_NUM_3      /* green  */
#define PIN_LED_LIGHT       GPIO_NUM_4      /* yellow */
#define PIN_LED_ALARM       GPIO_NUM_5      /* red    */
#define PIN_OLED_SDA        GPIO_NUM_6
#define PIN_OLED_SCL        GPIO_NUM_7
#define PIN_BTN_CONTROL     GPIO_NUM_21     /* SW2 */
#define PIN_BUZZER          GPIO_NUM_20
#define PIN_BTN_NETWORK     GPIO_NUM_10     /* SW1 */

#define OLED_I2C_ADDR       0x3C
#define LED_ON              1
#define LED_OFF             0
#define BTN_PRESSED         0               /* buttons pull the pin to GND */

/* Passive buzzer driven by the LEDC PWM peripheral */
#define BUZZER_TONE_HZ      2700
#define BUZZER_ON_MS        250             /* siren pattern while alarm is active */
#define BUZZER_OFF_MS       250

/* ------------------------------------------------------------------------
 * Sensor and alert settings
 * ------------------------------------------------------------------------ */
#define SENSOR_PERIOD_MS            2000    /* DHT11 read period (min 1 s)        */
#define SENSOR_FAULT_LIMIT          3       /* consecutive failed reads -> fault  */

#define TEMP_HIGH_DEFAULT_C         32      /* changeable from the RainMaker app  */
#define TEMP_HIGH_MIN_C             20
#define TEMP_HIGH_MAX_C             45
#define HUM_HIGH_DEFAULT_PCT        85
#define HUM_HIGH_MIN_PCT            40
#define HUM_HIGH_MAX_PCT            95
#define TEMP_HYSTERESIS_C           1.0f    /* back to normal 1 C below limit     */
#define HUM_HYSTERESIS_PCT          3.0f

#define COMFORT_WARM_C              28.0f   /* status text thresholds             */

/* Cloud reporting: report on a real change, or at least this often */
#define REPORT_TEMP_DELTA_C         0.5f
#define REPORT_HUM_DELTA_PCT        2.0f
#define REPORT_MAX_INTERVAL_MS      30000

/* ------------------------------------------------------------------------
 * Buttons
 * ------------------------------------------------------------------------ */
#define DEBOUNCE_MS                 50
#define BTN_POLL_MS                 100     /* hold-time sampling while pressed   */
#define NET_BTN_WIFI_RESET_MS       3000    /* SW1 held 3-10 s  -> Wi-Fi reset    */
#define NET_BTN_FACTORY_RESET_MS    10000   /* SW1 held >= 10 s -> factory reset  */
#define CTRL_BTN_LONG_MS            1500    /* SW2 held >= 1.5 s -> mute alarm    */

/* ------------------------------------------------------------------------
 * Connectivity recovery (event driven, exponential back-off)
 * ------------------------------------------------------------------------ */
#define WIFI_RETRY_MIN_MS           2000
#define WIFI_RETRY_MAX_MS           60000
#define CONN_SUPERVISOR_TICK_MS     1000

/* ------------------------------------------------------------------------
 * FreeRTOS: priorities (higher = more urgent) and stack sizes (bytes)
 * ------------------------------------------------------------------------ */
#define PRIO_BUTTON         7
#define PRIO_ALERT          6
#define PRIO_CONTROL        6
#define PRIO_SENSOR         5
#define PRIO_CONNECTIVITY   5
#define PRIO_CLOUD          4
#define PRIO_OTA            4
#define PRIO_BUZZER         3
#define PRIO_DISPLAY        2

#define STACK_SENSOR        3072
#define STACK_CLOUD         4096
#define STACK_ALERT         4096
#define STACK_CONTROL       4096
#define STACK_OTA           3072
#define STACK_CONNECTIVITY  4096
#define STACK_BUTTON        3072
#define STACK_BUZZER        2048
#define STACK_DISPLAY       3072

#define CONTROL_QUEUE_LEN   8
#define ALERT_QUEUE_LEN     5
#define OTA_QUEUE_LEN       4

#define DISPLAY_REFRESH_MS  1000
#define DISPLAY_MSG_MS      3000            /* how long a pop-up message stays    */
