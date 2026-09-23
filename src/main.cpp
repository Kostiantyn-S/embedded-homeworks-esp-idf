//main.c ESP32S3

#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/uart.h"
#include "driver/gpio.h"
#include "esp_log.h"

uart_port_t LINK_UART = UART_NUM_1;
int LINK_TX_PIN = 17;
gpio_num_t LINK_RX_PIN = GPIO_NUM_18;
int LINK_BAUD = 9600;
int RX_BUF_SIZE = 256;

gpio_num_t BTN_PIN = GPIO_NUM_0;
int ACK_TIMEOUT_MS = 200;
int MAX_RETRIES = 3;

static const char *TAG = "LINK";

gpio_num_t ESP_LED_PIN = GPIO_NUM_4;
static bool esp_led_on = false;

static char rx_line[32];
static size_t rx_line_len = 0;

static void handle_incoming_command(const char *cmd)
{
    if (strcmp(cmd, "ESP_ON") == 0) {
        esp_led_on = true;
        gpio_set_level(ESP_LED_PIN, 1);
        char ack[] = "ACK ESP_ON\n";
        uart_write_bytes(LINK_UART, ack, strlen(ack));
        ESP_LOGI(TAG, "RX <- ESP_ON, LED увімкнено");
    } else if (strcmp(cmd, "ESP_OFF") == 0) {
        esp_led_on = false;
        gpio_set_level(ESP_LED_PIN, 0);
        char ack[] = "ACK ESP_OFF\n";
        uart_write_bytes(LINK_UART, ack, strlen(ack));
        ESP_LOGI(TAG, "RX <- ESP_OFF, LED вимкнено");
    }
}

static void poll_incoming(void)
{
    uint8_t c;
    while (uart_read_bytes(LINK_UART, &c, 1, 0) == 1) {
        if (c == '\r') continue;
        if (c == '\n') {
            rx_line[rx_line_len] = '\0';
            handle_incoming_command(rx_line);
            rx_line_len = 0;
        } else if (rx_line_len < sizeof(rx_line) - 1) {
            rx_line[rx_line_len++] = (char)c;
        } else {
            rx_line_len = 0;
        }
    }
}

static void link_init(void)
{
    uart_config_t cfg = {};
    cfg.baud_rate  = LINK_BAUD;
    cfg.data_bits  = UART_DATA_8_BITS;
    cfg.parity     = UART_PARITY_DISABLE;
    cfg.stop_bits  = UART_STOP_BITS_1;
    cfg.flow_ctrl  = UART_HW_FLOWCTRL_DISABLE;
    cfg.source_clk = UART_SCLK_DEFAULT;
    ESP_ERROR_CHECK(uart_driver_install(LINK_UART, RX_BUF_SIZE, 0, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(LINK_UART, &cfg));
    ESP_ERROR_CHECK(uart_set_pin(LINK_UART, LINK_TX_PIN, LINK_RX_PIN,
                                 UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
    gpio_set_pull_mode(LINK_RX_PIN, GPIO_PULLUP_ONLY);
}

static bool read_line(char *buf, size_t len, int timeout_ms)
{
    size_t n = 0;
    TickType_t start = xTaskGetTickCount();

    while ((xTaskGetTickCount() - start) < pdMS_TO_TICKS(timeout_ms)) {
        uint8_t c;
        if (uart_read_bytes(LINK_UART, &c, 1, pdMS_TO_TICKS(10)) == 1) {
            if (c == '\r') continue;
            if (c == '\n') { buf[n] = '\0'; return true; }
            if (n < len - 1) buf[n++] = (char)c;
        }
    }
    buf[n] = '\0';
    return false;
}

static bool send_cmd(const char *cmd)
{
    char tx[16], expected[16], rx[32];
    int  tx_len = snprintf(tx, sizeof tx, "%s\n", cmd);
    snprintf(expected, sizeof expected, "ACK %s", cmd);

    for (int attempt = 1; attempt <= MAX_RETRIES; attempt++) {
        uart_flush_input(LINK_UART);
        uart_write_bytes(LINK_UART, tx, tx_len);
        ESP_LOGI(TAG, "TX -> %s (спроба %d)", cmd, attempt);

        if (read_line(rx, sizeof rx, ACK_TIMEOUT_MS) && strcmp(rx, expected) == 0) {
            ESP_LOGI(TAG, "RX <- %s", rx);
            return true;
        }
        ESP_LOGW(TAG, "NO ACK (отримано: '%s')", rx);
    }
    ESP_LOGE(TAG, "STM32 не відповідає після %d спроб", MAX_RETRIES);
    return false;
}

extern "C" void app_main(void)
{
    link_init();

    gpio_config_t btn = {};
    btn.pin_bit_mask = 1ULL << BTN_PIN;
    btn.mode         = GPIO_MODE_INPUT;
    btn.pull_up_en   = GPIO_PULLUP_ENABLE;
    btn.pull_down_en = GPIO_PULLDOWN_DISABLE;
    btn.intr_type    = GPIO_INTR_DISABLE;
    ESP_ERROR_CHECK(gpio_config(&btn));

    bool led_on = false;
    ESP_LOGI(TAG, "Старт. UART1 %d 8N1, TX=%d RX=%d, кнопка GPIO%d",
             LINK_BAUD, LINK_TX_PIN, LINK_RX_PIN, BTN_PIN);

    gpio_config_t led_conf = {};
    led_conf.pin_bit_mask = (1ULL << ESP_LED_PIN);
    led_conf.mode = GPIO_MODE_OUTPUT;
    ESP_ERROR_CHECK(gpio_config(&led_conf));

    while (1) {
        poll_incoming();

        if (gpio_get_level(BTN_PIN) == 0) {            
            vTaskDelay(pdMS_TO_TICKS(20));            
            if (gpio_get_level(BTN_PIN) == 0) {
                led_on = !led_on;
                if (!send_cmd(led_on ? "ON" : "OFF")) {
                    led_on = !led_on;                  
                }
                while (gpio_get_level(BTN_PIN) == 0) { 
                    vTaskDelay(pdMS_TO_TICKS(10));
                }
            }
        }
        
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}