///
/// @file esp_wifi.h
///
/// @brief ESP-IDF Wi-Fi status queries for ESP-NOW host tests.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once
// Wireless mode and channel responses are driven by each test to distinguish
// not-started from unavailable cases.

#include <stdint.h>

#include "esp_err.h"

enum {
    ESP_ERR_WIFI_NOT_INIT = 0x3001,
    ESP_ERR_WIFI_NOT_STARTED = 0x3002
};

typedef enum {
    WIFI_MODE_NULL = 0,
    WIFI_MODE_STA,
    WIFI_MODE_AP,
    WIFI_MODE_APSTA
} wifi_mode_t;

typedef enum {
    WIFI_SECOND_CHAN_NONE = 0
} wifi_second_chan_t;

esp_err_t esp_wifi_get_mode(wifi_mode_t *mode);
esp_err_t esp_wifi_get_home_channel(uint8_t *primary,
    wifi_second_chan_t *second);

// End of file.
