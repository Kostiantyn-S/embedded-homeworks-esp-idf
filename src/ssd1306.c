/*
 * ssd1306.c — мінімальний драйвер OLED SSD1306 128x64 по I2C (новий driver/i2c_master.h, ESP-IDF >= 5.2).
 *
 * Кожна I2C-посилка починається з control-байта:
 *   0x00 — далі йдуть команди
 *   0x40 — далі йдуть дані GDDRAM
 */
#include "ssd1306.h"
#include "font5x7.h"
#include <string.h>
#include "esp_check.h"

static const char *TAG = "ssd1306";

esp_err_t ssd1306_init(ssd1306_t *d, i2c_master_bus_handle_t bus, uint8_t addr)
{
    i2c_device_config_t cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address  = addr,
        .scl_speed_hz    = 400000,
    };
    ESP_RETURN_ON_ERROR(i2c_master_bus_add_device(bus, &cfg, &d->dev), TAG, "add device");

    static const uint8_t init_seq[] = {
        0x00,             /* control: command stream */
        0xAE,             /* display off */
        0xD5, 0x80,       /* clock divide */
        0xA8, 0x3F,       /* multiplex 64 */
        0xD3, 0x00,       /* display offset 0 */
        0x40,             /* start line 0 */
        0x8D, 0x14,       /* charge pump ON (живлення від 3.3 В) */
        0x20, 0x00,       /* horizontal addressing mode */
        0xA1,             /* segment remap */
        0xC8,             /* COM scan descending */
        0xDA, 0x12,       /* COM pins для 128x64 */
        0x81, 0xCF,       /* contrast */
        0xD9, 0xF1,       /* pre-charge */
        0xDB, 0x40,       /* VCOMH */
        0xA4,             /* відображати RAM */
        0xA6,             /* normal (не інверсія) */
        0xAF,             /* display on */
    };
    ESP_RETURN_ON_ERROR(i2c_master_transmit(d->dev, init_seq, sizeof init_seq, 100), TAG, "init seq");

    ssd1306_clear(d);
    return ssd1306_flush(d);
}

void ssd1306_clear(ssd1306_t *d)
{
    memset(d->fb, 0, sizeof d->fb);
}

void ssd1306_pixel(ssd1306_t *d, int x, int y, bool on)
{
    if (x < 0 || x >= SSD1306_W || y < 0 || y >= SSD1306_H) return;
    uint8_t *p = &d->fb[x + (y / 8) * SSD1306_W];
    uint8_t  m = (uint8_t)(1u << (y & 7));
    if (on) *p |= m; else *p &= (uint8_t)~m;
}

int ssd1306_char(ssd1306_t *d, int x, int y, char c, int scale)
{
    uint8_t uc = (uint8_t)c;
    if (uc < FONT_FIRST || uc > FONT_LAST) uc = '?';
    const uint8_t *g = font5x7[uc - FONT_FIRST];

    for (int col = 0; col < 5; col++) {
        for (int row = 0; row < 8; row++) {
            if (g[col] & (1u << row)) {
                for (int dx = 0; dx < scale; dx++)
                    for (int dy = 0; dy < scale; dy++)
                        ssd1306_pixel(d, x + col * scale + dx, y + row * scale + dy, true);
            }
        }
    }
    return x + 6 * scale;   /* 5 px символ + 1 px проміжок */
}

int ssd1306_text(ssd1306_t *d, int x, int y, const char *s, int scale)
{
    while (*s) x = ssd1306_char(d, x, y, *s++, scale);
    return x;
}

esp_err_t ssd1306_flush(ssd1306_t *d)
{
    static const uint8_t window[] = {
        0x00,
        0x21, 0x00, 0x7F,   /* column 0..127 */
        0x22, 0x00, 0x07,   /* page 0..7 */
    };
    ESP_RETURN_ON_ERROR(i2c_master_transmit(d->dev, window, sizeof window, 100), TAG, "window");

    uint8_t buf[1 + SSD1306_W];
    buf[0] = 0x40;          /* control: data */
    for (int page = 0; page < SSD1306_H / 8; page++) {
        memcpy(&buf[1], &d->fb[page * SSD1306_W], SSD1306_W);
        ESP_RETURN_ON_ERROR(i2c_master_transmit(d->dev, buf, sizeof buf, 100), TAG, "page");
    }
    return ESP_OK;
}
