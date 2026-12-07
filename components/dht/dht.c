/* Minimal DHT11 / DHT22 (AM2302) driver for ESP-IDF.
 * Protocol: host pulls the line LOW >= 1 ms, releases it; sensor answers
 * 80 us LOW + 80 us HIGH, then 40 bits. Each bit = 50 us LOW then HIGH for
 * ~27 us (bit 0) or ~70 us (bit 1). Data: hum(16) temp(16) checksum(8).
 * DHT22: values x10 in 16 bits.  DHT11: integer byte + decimal byte, and
 * the host start signal must be >= 18 ms instead of >= 1 ms.             */
#include <stdint.h>
#include "dht.h"
#include "esp_timer.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define START_LOW_US_DHT22  1200   /* host start signal, DHT22 (>= 1 ms)   */
#define START_LOW_MS_DHT11  30     /* host start signal, DHT11 (>= 18 ms)  */
#define TIMEOUT_US       200       /* longest legal single level is ~80 us  */
#define BIT_ONE_US       45        /* HIGH longer than this -> bit = 1      */

static gpio_num_t s_pin = GPIO_NUM_NC;
static dht_model_t s_model = DHT_MODEL_DHT22;
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;

esp_err_t dht22_init(gpio_num_t pin) { return dht_init(pin, DHT_MODEL_DHT22); }

esp_err_t dht_init(gpio_num_t pin, dht_model_t model)
{
    s_pin = pin;
    s_model = model;
    gpio_config_t io = {
        .pin_bit_mask = 1ULL << pin,
        .mode = GPIO_MODE_INPUT_OUTPUT_OD,     /* open drain: write 0 = pull low */
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    esp_err_t err = gpio_config(&io);
    gpio_set_level(pin, 1);                    /* release the bus (idle high)   */
    return err;
}

/* Wait while the line stays at 'level'; return how long it stayed, or -1 */
static int level_time_us(int level)
{
    int64_t start = esp_timer_get_time();
    while (gpio_get_level(s_pin) == level) {
        if (esp_timer_get_time() - start > TIMEOUT_US) return -1;
    }
    return (int)(esp_timer_get_time() - start);
}

esp_err_t dht_read(float *temperature_c, float *humidity_pct)
{
    uint8_t data[5] = {0};
    esp_err_t err = ESP_OK;

    gpio_set_level(s_pin, 0);                  /* start signal               */
    if (s_model == DHT_MODEL_DHT11) {
        /* >= 18 ms LOW: sleep instead of busy-waiting so Wi-Fi and the other
         * tasks keep running (30 ms request = at least 20 ms at a 100 Hz tick) */
        vTaskDelay(pdMS_TO_TICKS(START_LOW_MS_DHT11));
    } else {
        esp_rom_delay_us(START_LOW_US_DHT22);
    }

    portENTER_CRITICAL(&s_mux);                /* timing critical: ~5 ms     */
    gpio_set_level(s_pin, 1);                  /* release, sensor responds   */
    if (level_time_us(1) < 0 ||                /* host release time          */
        level_time_us(0) < 0 ||                /* sensor 80 us LOW           */
        level_time_us(1) < 0) {                /* sensor 80 us HIGH          */
        err = ESP_ERR_TIMEOUT;
    } else {
        for (int i = 0; i < 40; i++) {
            if (level_time_us(0) < 0) { err = ESP_ERR_TIMEOUT; break; }
            int high = level_time_us(1);
            if (high < 0) { err = ESP_ERR_TIMEOUT; break; }
            data[i / 8] <<= 1;
            if (high > BIT_ONE_US) data[i / 8] |= 1;
        }
    }
    portEXIT_CRITICAL(&s_mux);

    if (err != ESP_OK) return err;
    if ((uint8_t)(data[0] + data[1] + data[2] + data[3]) != data[4])
        return ESP_ERR_INVALID_CRC;

    if (s_model == DHT_MODEL_DHT11) {          /* integer + decimal bytes    */
        *humidity_pct  = data[0] + data[1] / 10.0f;
        *temperature_c = data[2] + (data[3] & 0x7F) / 10.0f;
        if (data[3] & 0x80) *temperature_c = -*temperature_c;
        return ESP_OK;
    }
    *humidity_pct = ((data[0] << 8) | data[1]) / 10.0f;
    int16_t t = ((data[2] & 0x7F) << 8) | data[3];
    if (data[2] & 0x80) t = -t;                /* bit 15 = negative          */
    *temperature_c = t / 10.0f;
    return ESP_OK;
}
