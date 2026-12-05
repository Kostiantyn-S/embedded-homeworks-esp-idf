// ESP32-S3 / ESP-IDF 6.1 — заготовка для live coding.
// Етап 1: STA + SNTP + HTTPS Weather.
// Етап 2: APSTA + HTTP Server + NVS.

#include <stdio.h>
#include <string.h>
#include <time.h>
#include <stdbool.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_wifi.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "esp_http_server.h"
#include "esp_system.h"
#include "esp_mac.h"
#include "nvs.h"
#include "net/if.h"
#include "setup_page.h"

// Параметри STA для першого етапу.
#define WIFI_SSID "TP-Link_BBC4"
#define WIFI_PASS "87625141"

// Параметри AP для фінального етапу.
#define AP_PASS "setup1234"

// Прапорці EventGroup.
#define IP_READY BIT0
#define RETRY_WIFI BIT1
#define RESTART_REQUEST BIT2
#define AP_READY BIT3

// Тип даних для збереження налаштувань Wi-Fi у NVS.
typedef struct {
    char ssid[33];
    char password[64];
} credentials_t;

// Глобальні змінні та константи.
static const char *TAG = "WIFI_LESSON";
static EventGroupHandle_t wifi_events;
static bool sta_configured;
static esp_netif_t *ap_netif;

// Етап 1. STA + SNTP + HTTPS Weather.
static void init_nvs(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK (nvs_flash_erase());
        err = nvs_flash_init();
    }

    ESP_ERROR_CHECK(err);
}

static void connect_sta(void)
{
    esp_err_t err = esp_wifi_connect();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Connect:%s", esp_err_to_name(err));
        xEventGroupSetBits(wifi_events, RETRY_WIFI);
    }
}

static void wifi_event(void *arg, esp_event_base_t base,
                       int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        if (sta_configured) connect_sta();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        xEventGroupClearBits(wifi_events, IP_READY);
        if (sta_configured) xEventGroupSetBits(wifi_events, RETRY_WIFI);
        ESP_LOGW(TAG, "STA disconnected");
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *event = data;
        ESP_LOGI(TAG, "STA IP: " IPSTR, IP2STR (&event->ip_info.ip));
        xEventGroupClearBits(wifi_events, RETRY_WIFI);
        xEventGroupSetBits(wifi_events, IP_READY);
    }
}

static void init_network(void)
{
    wifi_events = xEventGroupCreate();
    configASSERT(wifi_events);
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();
    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK (esp_wifi_init(&init));

    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_event, NULL));

    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, wifi_event, NULL));
}

static bool get_time(EventBits_t bits)
{
    static bool sntp_started = false;
    static bool synchronized = false;

    if ((bits & IP_READY) && !sntp_started) {
        esp_sntp_config_t config = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
        ESP_ERROR_CHECK(esp_netif_sntp_init(&config));
        sntp_started = true;
        ESP_LOGI(TAG, "Waiting for SNTP server...");
    }

    if (sntp_started && !synchronized && (bits & IP_READY)) {
        if (esp_netif_sntp_sync_wait(pdMS_TO_TICKS(1000)) == ESP_OK) {
            synchronized = true;
            ESP_LOGI(TAG, "Time syncronized!");
        }
    }

    if (synchronized) {
        time_t now = time(NULL);
        struct tm utc;
        char text[32];
        gmtime_r (&now, &utc);
        strftime (text, sizeof(text), "%Y-%m-%d %H:%M:%S UTC", &utc);
        printf ("%s%s\n", text, (bits& IP_READY) ? "": "(offline)");
    }

    return synchronized;
}

static void get_weather(void)
{
    esp_http_client_config_t config = {
        .url = "https://api.open-meteo.com/v1/forecast?latitude=50.62&longitude=26.25&current=temperature_2m,relative_humidity_2m",
        .method = HTTP_METHOD_GET,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .timeout_ms = 10000
    };

    esp_http_client_handle_t client = esp_http_client_init(&config);

    if (client == NULL) {
        ESP_LOGW (TAG, "HTTP init failed");
        return;
    };

    esp_err_t err = esp_http_client_open(client, 0);
    if (err != ESP_OK) {
        ESP_LOGW (TAG, "HTTP open: %s", esp_err_to_name(err));
        esp_http_client_cleanup(client);
        return;
    };

    if (esp_http_client_fetch_headers(client) >= 0) {
        printf ("Weather HTTP status: %d\n", esp_http_client_get_status_code(client));
        char buffer[512];
        int len;
        while ((len = esp_http_client_read(client, buffer, sizeof(buffer)-1))> 0) {
            buffer[len] = '\0';
            printf("%s", buffer);
        }
        printf ("\n");

        if (len<0 || !esp_http_client_is_complete_data_received(client)) {
            ESP_LOGW(TAG, "Incomplete HTTP response");
        }
    } else {
        ESP_LOGW(TAG, "HTTP headers failed");
    }

    esp_http_client_close(client);
    esp_http_client_cleanup(client);
}

static void service_loop(void)
{
    unsigned retry_ticks = 0;
    bool weather_requested = false;
    TickType_t last_weather = 0;

    while (1) {
        EventBits_t bits = xEventGroupGetBits(wifi_events);
        if ((bits & RETRY_WIFI) && !(bits & IP_READY)) {
            if (++retry_ticks >= 5) {
                retry_ticks = 0;
                xEventGroupClearBits(wifi_events, RETRY_WIFI);
                connect_sta();
            }
        } else {
            retry_ticks = 0;
        }

        bool time_ready = get_time(bits);
        bits = xEventGroupGetBits(wifi_events);
        TickType_t now = xTaskGetTickCount();

        if (time_ready && (bits & IP_READY) && (!weather_requested || now - last_weather >= pdMS_TO_TICKS(60000))) {
            get_weather();
            last_weather = xTaskGetTickCount();
            weather_requested = true;
        }

        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

// Етап 2. APSTA + HTTP Server + NVS.
static bool load_credentials(credentials_t *cred)
{
    return false; // Тимчасова заглушка.
}

static esp_err_t save_credentials(const credentials_t *cred)
{
    return ESP_FAIL; // Тимчасова заглушка.
}

static esp_err_t get_handler(httpd_req_t *req)
{
    return ESP_FAIL; // Тимчасова заглушка.
}

static esp_err_t post_handler(httpd_req_t *req)
{
    return ESP_FAIL; // Тимчасова заглушка.
}

static void start_web_server(void)
{
}

// Точка входу. Доповнюємо на обох етапах.
void app_main(void)
{
    init_nvs();
    init_network();
    wifi_config_t sta = {
        .sta = {
            .ssid = WIFI_SSID,
            .password = WIFI_PASS
        }
    };

    sta_configured = true;
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &sta));
    ESP_ERROR_CHECK(esp_wifi_start());

    service_loop();
}