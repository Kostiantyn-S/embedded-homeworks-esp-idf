#ifndef SSD1306_DRIVER_H
#define SSD1306_DRIVER_H

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "driver/i2c_master.h"

#define SSD1306_W 128
#define SSD1306_H 64

typedef struct {
    i2c_master_dev_handle_t dev;
    uint8_t fb[SSD1306_W * SSD1306_H / 8];   /* framebuffer 1 КБ, сторінки по 8 рядків */
} ssd1306_t;

esp_err_t ssd1306_init(ssd1306_t *d, i2c_master_bus_handle_t bus, uint8_t addr);
void      ssd1306_clear(ssd1306_t *d);
void      ssd1306_pixel(ssd1306_t *d, int x, int y, bool on);
int       ssd1306_char(ssd1306_t *d, int x, int y, char c, int scale);          /* повертає нову x */
int       ssd1306_text(ssd1306_t *d, int x, int y, const char *s, int scale);
esp_err_t ssd1306_flush(ssd1306_t *d);   /* відправити framebuffer на дисплей */

#endif
