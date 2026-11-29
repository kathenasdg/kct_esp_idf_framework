///
/// @file kct_esp_microcontrollers_esp_now_status.c
///
/// @brief Shared plain-English ESP-NOW status descriptions.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include "kct_esp_microcontrollers.h"

/// @brief Explain the ESP-NOW state in plain English.
const char *kct_esp_microcontrollers_describe_esp_now(
    kct_esp_microcontrollers_esp_now_state state)
{
    switch(state) {
        case KCT_ESP_MICROCONTROLLERS_ESP_NOW_DISABLED:
            return "Not included in this build";
        case KCT_ESP_MICROCONTROLLERS_ESP_NOW_NO_WIFI:
            return "No built-in Wi-Fi on this chip";
        case KCT_ESP_MICROCONTROLLERS_ESP_NOW_WIFI_UNINITIALISED:
            return "Wi-Fi not initialised";
        case KCT_ESP_MICROCONTROLLERS_ESP_NOW_WIFI_STOPPED:
            return "Wi-Fi not started";
        case KCT_ESP_MICROCONTROLLERS_ESP_NOW_UNINITIALISED:
            return "ESP-NOW not initialised";
        case KCT_ESP_MICROCONTROLLERS_ESP_NOW_ACTIVE:
            return "ESP-NOW ready";
        case KCT_ESP_MICROCONTROLLERS_ESP_NOW_ERROR:
            return "Driver check failed";
        default:
            return "Unknown";
    }
}

// End of file.
