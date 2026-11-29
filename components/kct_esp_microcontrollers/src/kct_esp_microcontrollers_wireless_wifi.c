///
/// @file kct_esp_microcontrollers_wireless_wifi.c
///
/// @brief Inspect Wi-Fi readiness without changing its driver state.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include "esp_wifi.h"

#include "kct_esp_microcontrollers_wireless_internal.h"

esp_err_t kct_esp_microcontrollers_check_wifi(
    kct_esp_microcontrollers_wireless_information *information)
{
    if(information == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    kct_esp_microcontrollers_wireless_prepare(information, true,
        CHIP_FEATURE_WIFI_BGN);
    if(!information->chip_has_hardware) {
        return ESP_OK;
    }

    wifi_mode_t mode = WIFI_MODE_NULL;
    esp_err_t result = esp_wifi_get_mode(&mode);
    if(result == ESP_ERR_WIFI_NOT_INIT) {
        return ESP_OK;
    }

    if(result != ESP_OK) {
        information->status = KCT_ESP_MICROCONTROLLERS_WIRELESS_CHECK_FAILED;
        information->check_error = result;
        return result;
    }

    information->status = KCT_ESP_MICROCONTROLLERS_WIRELESS_NOT_STARTED;
    if(mode == WIFI_MODE_NULL) {
        return ESP_OK;
    }

    uint8_t channel = 0u;
    wifi_second_chan_t second_channel = WIFI_SECOND_CHAN_NONE;
    result = esp_wifi_get_home_channel(&channel, &second_channel);
    if(result == ESP_ERR_WIFI_NOT_INIT) {
        information->status =
            KCT_ESP_MICROCONTROLLERS_WIRELESS_NOT_INITIALISED;
    } else if(result == ESP_ERR_WIFI_NOT_STARTED) {
        information->status = KCT_ESP_MICROCONTROLLERS_WIRELESS_NOT_STARTED;
    } else if(result == ESP_OK) {
        information->status =
            KCT_ESP_MICROCONTROLLERS_WIRELESS_CONTROLLER_ENABLED;
    } else {
        information->status = KCT_ESP_MICROCONTROLLERS_WIRELESS_CHECK_FAILED;
        information->check_error = result;
    }

    return result == ESP_ERR_WIFI_NOT_INIT ||
        result == ESP_ERR_WIFI_NOT_STARTED ? ESP_OK : result;
}

// End of file.
