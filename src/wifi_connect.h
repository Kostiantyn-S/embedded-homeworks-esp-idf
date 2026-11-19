#pragma once

// Змінити перед прошивкою (лише навчальна Wi-Fi мережа).
#define WIFI_SSID "TP-Link_BBC4"
#define WIFI_PASS "87625141"

// Ініціалізує Wi-Fi і чекає, поки ESP32 отримає IP-адресу.
void wifi_connect(void);