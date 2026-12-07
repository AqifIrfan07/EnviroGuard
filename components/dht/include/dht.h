/* Minimal DHT11 / DHT22 (AM2302) driver - single-wire protocol, bit-banged.
 * Read the sensor at most once every 2 s (DHT22) / 1 s (DHT11). */
#pragma once
#include "esp_err.h"
#include "driver/gpio.h"

#define DHT22_MIN_INTERVAL_MS 2000

typedef enum { DHT_MODEL_DHT11 = 11, DHT_MODEL_DHT22 = 22 } dht_model_t;

/* choose the sensor model (default DHT22) */
esp_err_t dht_init(gpio_num_t pin, dht_model_t model);

esp_err_t dht22_init(gpio_num_t pin);
/* temperature in degC, humidity in %RH. ESP_ERR_TIMEOUT / ESP_ERR_INVALID_CRC on failure */
esp_err_t dht_read(float *temperature_c, float *humidity_pct);
