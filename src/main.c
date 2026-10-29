#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "driver/i2c_master.h"
#include "ssd1306.h"
#include "ds1307.h"

#define PIN_SDA    8
#define PIN_SCL    9
#define OLED_ADDR  0x3C

#define TEXT_SCALE 4
#define TEXT_X     2
#define TEXT_Y     ((OLED_H - 5 * TEXT_SCALE) / 2)

#define DATE_SCALE   2
#define DATE_Y       4

#define TIME_SCALE   4
#define TIME_Y       26
#define SEC_SCALE    2
#define SEC_GAP      4
#define BOLD_OFFSET  1

#define BAR_X        4
#define BAR_W        120
#define BAR_Y        56
#define BAR_H        6

static const char *TAG = "clock";

static const ds1307_time_t new_time = {
    .sec   = 0,
    .min   = 30,
    .hour  = 12,
    .dow   = 1,
    .day   = 17,
    .month = 8,
    .year  = 2026,
};

static i2c_master_bus_handle_t i2c_bus_init(void)
{
    i2c_master_bus_config_t bus_cfg = {
        .i2c_port                     = I2C_NUM_0,
        .sda_io_num                   = PIN_SDA,
        .scl_io_num                   = PIN_SCL,
        .clk_source                   = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt            = 7,
        .flags.enable_internal_pullup = true,
    };
    i2c_master_bus_handle_t bus;
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus_cfg, &bus));
    return bus;
}

static const char *day_name(const ds1307_time_t *t)
{
    static const char *const names[] = { "SUN","MON","TUE","WED","THU","FRI","SAT" };
    static const int off[] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };

    if (t->month < 1 || t->month > 12) return "---";

    int y = t->year - (t->month < 3);
    int dow = (y + y / 4 - y / 100 + y / 400 + off[t->month - 1] + t->day) % 7;
    return names[dow];
}

static void draw_centered(int y, const char *s, int scale)
{
    fb_text((OLED_W - fb_text_width(s, scale)) / 2, y, s, scale);
}

static void rtc_setup(i2c_master_bus_handle_t bus)
{
    ESP_ERROR_CHECK(ds1307_init(bus));

    bool running;
    ESP_ERROR_CHECK(ds1307_is_running(&running));
    if (!running) {
        ESP_ERROR_CHECK(ds1307_set_time(&new_time));
        ESP_LOGI(TAG, "Годинник стояв — час встановлено");
    }
}

/* «Жирний» текст: малюємо двічі зі зсувом на 1 піксель */
static void draw_bold(int x, int y, const char *s, int scale)
{
    fb_text(x, y, s, scale);
    fb_text(x + BOLD_OFFSET, y, s, scale);
}

/* Смужка секунд: рамка + заливка, до кінця заповнюється на 59-й секунді */
static void draw_seconds_bar(int sec)
{
    fb_rect(BAR_X, BAR_Y, BAR_W, BAR_H, true);

    int fill = (sec + 1) * (BAR_W - 2) / 60;
    fb_rect_fill(BAR_X + 1, BAR_Y + 1, fill, BAR_H - 2, true);
}

static void display_update(const ds1307_time_t *t)
{
    char date[20], hm[8], ss[4];

    snprintf(date, sizeof date, "%s %02d.%02d.%04d",
             day_name(t), t->day, t->month, t->year);

    /* двокрапка видима на парних секундах, на непарних замінюється пробілом тієї ж ширини */
    snprintf(hm, sizeof hm, "%02d%c%02d",
             t->hour, (t->sec % 2) ? ' ' : ':', t->min);
    snprintf(ss, sizeof ss, "%02d", t->sec);

    int hm_w = fb_text_width(hm, TIME_SCALE) + BOLD_OFFSET;
    int ss_w = fb_text_width(ss, SEC_SCALE);
    int x0   = (OLED_W - (hm_w + SEC_GAP + ss_w)) / 2;

    /* секунди вирівняні по нижньому краю великих цифр */
    int ss_y = TIME_Y + 5 * TIME_SCALE - 5 * SEC_SCALE;

    fb_clear();
    draw_centered(DATE_Y, date, DATE_SCALE);
    draw_bold(x0, TIME_Y, hm, TIME_SCALE);
    fb_text(x0 + hm_w + SEC_GAP, ss_y, ss, SEC_SCALE);
    draw_seconds_bar(t->sec);
    oled_flush();
}

void app_main(void)
{
    i2c_master_bus_handle_t bus = i2c_bus_init();
    oled_init(bus, OLED_ADDR);
    rtc_setup(bus);

    ds1307_time_t t;
    int last_sec = -1;

    while (1) {
        if (ds1307_get_time(&t) == ESP_OK) {
            if (t.sec != last_sec) {
                last_sec = t.sec;
                display_update(&t);
                ESP_LOGI(TAG, "%02d:%02d:%02d", t.hour, t.min, t.sec);
            }
        } else {
            ESP_LOGE(TAG, "Помилка читання годинника");
            fb_clear();
            draw_centered(TIME_Y, "--:--:--", TIME_SCALE);
            oled_flush();
            last_sec = -1;
        }
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}