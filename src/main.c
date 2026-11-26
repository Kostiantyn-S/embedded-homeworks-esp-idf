/*
 * main.c — вузол відображення (ESP32-S3, ESP-IDF, чистий C).
 *
 *   SPI2 slave (CS=10, SCLK=12, MOSI=11, MISO=13) <- STM32: кадр 32 Б з часом і даними BME280
 *   I2C0 master (SDA=8, SCL=9)                    -> SSD1306 0x3C: вивід на екран
 *   UART1 (TX=17, RX=18)                         <-> STM32: текстові команди / відповіді
 *   Консоль (USB, Serial Monitor)                 -> команди, які пересилаються на STM32
 *
 * Задачі FreeRTOS:
 *   spi_task      — приймає кадри, перевіряє magic/CRC, кладе в чергу (xQueueOverwrite)
 *   display_task  — бере останній кадр і перемальовує екран
 *   uart_rx_task  — читає відповіді STM32, показує їх у статус-рядку
 *   console_task  — читає рядки з консолі і шле їх на STM32
 */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/spi_slave.h"
#include "driver/uart.h"
#include "esp_heap_caps.h"
#include "esp_log.h"

#include "link_protocol.h"
#include "ssd1306.h"
#include "font5x7.h"

static const char *TAG = "node";

/* ---------- піни ---------- */
#define PIN_I2C_SDA   8
#define PIN_I2C_SCL   9
#define OLED_ADDR     0x3C

#define LINK_SPI      SPI2_HOST
#define PIN_SPI_CS    10
#define PIN_SPI_MOSI  11
#define PIN_SPI_SCLK  12
#define PIN_SPI_MISO  13

#define LINK_UART     UART_NUM_1
#define PIN_UART_TX   17   /* -> STM32 PA10 (RX) */
#define PIN_UART_RX   18   /* <- STM32 PA9  (TX) */
#define LINK_BAUD     115200

#define LINK_TIMEOUT_MS 3000   /* якщо кадрів немає довше — "NO SPI LINK" */

/* ---------- спільний стан ---------- */
static QueueHandle_t     s_frame_q;      /* довжина 1 — завжди останній кадр */
static SemaphoreHandle_t s_status_mtx;
static char              s_status[22] = "wait STM32...";   /* 21 символ = ширина екрана */
static volatile uint32_t s_frames_ok, s_frames_bad;

static void set_status(const char *msg)
{
    xSemaphoreTake(s_status_mtx, portMAX_DELAY);
    strncpy(s_status, msg, sizeof s_status - 1);
    s_status[sizeof s_status - 1] = '\0';
    xSemaphoreGive(s_status_mtx);
}

static void get_status(char *out, size_t n)
{
    xSemaphoreTake(s_status_mtx, portMAX_DELAY);
    strncpy(out, s_status, n - 1);
    out[n - 1] = '\0';
    xSemaphoreGive(s_status_mtx);
}

/* ================= SPI slave ================= */
static void spi_task(void *arg)
{
    spi_bus_config_t bus = {
        .mosi_io_num   = PIN_SPI_MOSI,
        .miso_io_num   = PIN_SPI_MISO,
        .sclk_io_num   = PIN_SPI_SCLK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
    };
    spi_slave_interface_config_t slv = {
        .mode         = 0,            /* CPOL=0, CPHA=0 — як у STM32 */
        .spics_io_num = PIN_SPI_CS,
        .queue_size   = 1,
        .flags        = 0,
    };
    /* Підтяжки, щоб не ловити "фантомні" транзакції, коли STM32 не підключений */
    gpio_set_pull_mode(PIN_SPI_MOSI, GPIO_PULLUP_ONLY);
    gpio_set_pull_mode(PIN_SPI_SCLK, GPIO_PULLUP_ONLY);
    gpio_set_pull_mode(PIN_SPI_CS,   GPIO_PULLUP_ONLY);

    ESP_ERROR_CHECK(spi_slave_initialize(LINK_SPI, &bus, &slv, SPI_DMA_CH_AUTO));

    /* Буфери для DMA мають бути в DMA-доступній пам'яті і вирівняні на 4 */
    uint8_t *rx = heap_caps_calloc(1, LINK_FRAME_SIZE, MALLOC_CAP_DMA);
    uint8_t *tx = heap_caps_calloc(1, LINK_FRAME_SIZE, MALLOC_CAP_DMA);
    assert(rx && tx);

    ESP_LOGI(TAG, "SPI slave ready");

    for (;;) {
        memset(rx, 0, LINK_FRAME_SIZE);
        spi_slave_transaction_t t = {
            .length    = LINK_FRAME_SIZE * 8,   /* у бітах */
            .rx_buffer = rx,
            .tx_buffer = tx,                    /* ACK попереднього кадру піде по MISO */
        };
        /* Блокується, доки master (STM32) не опустить CS і не відклокає кадр */
        if (spi_slave_transmit(LINK_SPI, &t, portMAX_DELAY) != ESP_OK) continue;

        if (t.trans_len != LINK_FRAME_SIZE * 8) {
            s_frames_bad++;
            ESP_LOGW(TAG, "SPI: got %u bits, expected %u", (unsigned)t.trans_len, LINK_FRAME_SIZE * 8);
            continue;
        }

        link_frame_t f;
        memcpy(&f, rx, sizeof f);
        uint8_t crc = link_crc8(rx, LINK_FRAME_SIZE - 1);
        if (f.magic0 != LINK_MAGIC0 || f.magic1 != LINK_MAGIC1 ||
            f.version != LINK_VERSION || crc != f.crc8) {
            s_frames_bad++;
            ESP_LOGW(TAG, "SPI: bad frame (magic %02X %02X, crc %02X/%02X)",
                     f.magic0, f.magic1, crc, f.crc8);
            continue;
        }

        s_frames_ok++;
        tx[0] = LINK_ACK_BYTE;
        tx[1] = f.seq;
        xQueueOverwrite(s_frame_q, &f);
        ESP_LOGD(TAG, "SPI frame seq=%u", f.seq);
    }
}

/* ================= UART: відповіді від STM32 ================= */
static void uart_rx_task(void *arg)
{
    char line[64];
    size_t len = 0;
    uint8_t c;

    for (;;) {
        if (uart_read_bytes(LINK_UART, &c, 1, portMAX_DELAY) != 1) continue;

        if (c == '\n' || c == '\r') {
            if (len) {
                line[len] = '\0';
                ESP_LOGI(TAG, "STM32> %s", line);
                set_status(line);
                len = 0;
            }
        } else if (len < sizeof line - 1) {
            line[len++] = (char)c;
        } else {
            len = 0;
        }
    }
}

/* ================= Консоль -> UART ================= */
static void console_task(void *arg)
{
    char line[64];
    size_t len = 0;

    printf("\nCommands (forwarded to STM32 over UART):\n"
           "  PING\n  STAT\n  SET hh:mm:ss dd.mm.yy   (e.g. SET 16:30:00 21.11.26)\n\n");

    for (;;) {
        char c;
        /* stdin консолі неблокуючий: read() повертає <= 0, якщо даних немає */
        if (read(STDIN_FILENO, &c, 1) == 1) {
            if (c == '\n' || c == '\r') {
                if (len) {
                    line[len] = '\0';
                    ESP_LOGI(TAG, "-> STM32: %s", line);
                    uart_write_bytes(LINK_UART, line, len);
                    uart_write_bytes(LINK_UART, "\n", 1);
                    len = 0;
                }
            } else if (len < sizeof line - 1) {
                line[len++] = (char)toupper((unsigned char)c);
            }
        } else {
            vTaskDelay(pdMS_TO_TICKS(20));
        }
    }
}

/* ================= Дисплей ================= */
static void display_task(void *arg)
{
    ssd1306_t *oled = arg;
    static const char *DOW[] = { "---", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun" };

    link_frame_t f;
    bool       have    = false;
    TickType_t last_rx = 0;
    char       buf[32];

    for (;;) {
        if (xQueueReceive(s_frame_q, &f, pdMS_TO_TICKS(250)) == pdTRUE) {
            have    = true;
            last_rx = xTaskGetTickCount();
        }
        bool stale = !have || (xTaskGetTickCount() - last_rx) > pdMS_TO_TICKS(LINK_TIMEOUT_MS);

        ssd1306_clear(oled);

        if (stale) {
            ssd1306_text(oled, 10, 8, "NO SPI", 2);
            ssd1306_text(oled, 34, 26, "LINK", 2);
        } else {
            /* Рядок 0: час великим шрифтом */
            if (f.flags & LINK_FLAG_RTC_OK) {
                snprintf(buf, sizeof buf, "%02u:%02u:%02u", f.hour, f.min, f.sec);
                ssd1306_text(oled, 16, 0, buf, 2);   /* 8 симв * 12 px = 96 px, по центру */
                snprintf(buf, sizeof buf, "%s %02u.%02u.20%02u",
                         DOW[f.dow <= 7 ? f.dow : 0], f.day, f.month, f.year);
                ssd1306_text(oled, 22, 17, buf, 1);
            } else {
                ssd1306_text(oled, 10, 4, "RTC ERROR", 2);
            }

            /* T / H / P */
            if (f.flags & LINK_FLAG_BME_OK) {
                int t  = f.temp_x100;
                int ta = abs(t);
                if (f.flags & LINK_FLAG_HUM_OK) {
                    snprintf(buf, sizeof buf, "T:%s%d.%d" FONT_DEGREE "C  H:%u.%u%%",
                             t < 0 ? "-" : "", ta / 100, (ta % 100) / 10,
                             f.hum_x100 / 100, (f.hum_x100 % 100) / 10);
                } else {
                    snprintf(buf, sizeof buf, "T:%s%d.%d" FONT_DEGREE "C  H:n/a",
                             t < 0 ? "-" : "", ta / 100, (ta % 100) / 10);
                }
                ssd1306_text(oled, 0, 28, buf, 1);

                unsigned pa   = (unsigned)f.press_pa;
                unsigned mmhg = (unsigned)(((uint64_t)pa * 75 + 5000) / 10000);  /* 1 Па = 0.0075 мм рт.ст. */
                snprintf(buf, sizeof buf, "P:%u.%uhPa %ummHg", pa / 100, (pa % 100) / 10, mmhg);
                ssd1306_text(oled, 0, 38, buf, 1);
            } else {
                ssd1306_text(oled, 0, 30, "BME280 ERROR", 1);
            }
        }

        /* Діагностика SPI + останній рядок з UART */
        snprintf(buf, sizeof buf, "SPI ok:%u err:%u", (unsigned)s_frames_ok, (unsigned)s_frames_bad);
        ssd1306_text(oled, 0, 47, buf, 1);
        get_status(buf, 22);
        ssd1306_text(oled, 0, 56, buf, 1);

        if (ssd1306_flush(oled) != ESP_OK) {
            ESP_LOGW(TAG, "OLED flush failed");
        }
    }
}

/* ================= app_main ================= */
void app_main(void)
{
    s_frame_q    = xQueueCreate(1, sizeof(link_frame_t));
    s_status_mtx = xSemaphoreCreateMutex();

    /* UART1 до STM32 */
    uart_config_t uc = {
        .baud_rate  = LINK_BAUD,
        .data_bits  = UART_DATA_8_BITS,
        .parity     = UART_PARITY_DISABLE,
        .stop_bits  = UART_STOP_BITS_1,
        .flow_ctrl  = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    ESP_ERROR_CHECK(uart_driver_install(LINK_UART, 1024, 0, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(LINK_UART, &uc));
    ESP_ERROR_CHECK(uart_set_pin(LINK_UART, PIN_UART_TX, PIN_UART_RX,
                                 UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));

    /* I2C0 + OLED */
    i2c_master_bus_config_t bc = {
        .i2c_port          = I2C_NUM_0,
        .sda_io_num        = PIN_I2C_SDA,
        .scl_io_num        = PIN_I2C_SCL,
        .clk_source        = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,   /* на модулі зазвичай є свої 4.7k — це запас */
    };
    i2c_master_bus_handle_t i2c_bus;
    ESP_ERROR_CHECK(i2c_new_master_bus(&bc, &i2c_bus));

    static ssd1306_t oled;
    ESP_ERROR_CHECK(ssd1306_init(&oled, i2c_bus, OLED_ADDR));

    xTaskCreate(spi_task,     "spi",     4096, NULL,  6, NULL);
    xTaskCreate(uart_rx_task, "uart_rx", 3072, NULL,  5, NULL);
    xTaskCreate(display_task, "display", 4096, &oled, 4, NULL);
    xTaskCreate(console_task, "console", 3072, NULL,  3, NULL);

    /* Пінгуємо STM32 на старті — перевірка UART-лінку */
    uart_write_bytes(LINK_UART, "PING\n", 5);
}
