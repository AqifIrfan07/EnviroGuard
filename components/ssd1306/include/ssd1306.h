/* Minimal SSD1306 I2C OLED driver (ESP-IDF v5.2+ / v6).
 * Panel: 0.91" 128x32 (default) or 0.96" 128x64 - set OLED_HEIGHT below.
 * Text is 6x8 px per character -> 21 characters x 4 lines (128x32).
 * NOT thread-safe: if more than one task writes to the OLED, protect every
 * call with a mutex (the questions do this explicitly).                   */
#pragma once
#include <stdint.h>
#include "esp_err.h"

#define OLED_WIDTH     128
#ifndef OLED_HEIGHT
#define OLED_HEIGHT    32                  /* 0.91" panel; 64 for a 0.96" panel */
#endif
#define OLED_LINES     (OLED_HEIGHT / 8)   /* 4 lines (128x32) / 8 (128x64) */
#define OLED_COLS      (OLED_WIDTH / 6)    /* 21 characters per line       */
#define OLED_DEG       "\x80"              /* degree sign in this font     */
#define OLED_OMEGA     "\x7F"              /* Ohm sign in this font        */

esp_err_t oled_init(int sda_gpio, int scl_gpio, uint8_t i2c_addr);

/* drawing into the frame buffer (nothing is sent until a show call) */
void oled_clear(void);
void oled_clear_line(int line);                          /* 0..OLED_LINES-1 */
void oled_text(int x, int y, const char *s, int scale);  /* pixel position  */
void oled_print_line(int line, const char *s);           /* clears + prints */
int  oled_print_wrapped(int line, const char *s, int max_lines); /* returns lines used */

/* sending the frame buffer to the panel */
esp_err_t oled_show(void);                 /* whole screen (~25 ms)         */
esp_err_t oled_show_line(int line);        /* one 8-px text line (~3 ms)    */
