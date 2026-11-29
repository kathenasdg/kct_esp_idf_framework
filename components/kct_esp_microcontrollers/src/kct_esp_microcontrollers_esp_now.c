///
/// @file kct_esp_microcontrollers_esp_now.c
///
/// @brief Read-only ESP-NOW build and driver readiness checks.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <string.h>

#include "esp_now.h"
#include "esp_wifi.h"

#include "kct_esp_microcontrollers.h"

// CMake selects this implementation only for a build with local Wi-Fi.
// A separate unavailable implementation handles targets without that
// driver. No compile-time branches are needed inside these C functions.

/// @brief Keep a driver failure and its error code in one place.
static esp_err_t kct_esp_microcontrollers_esp_now_driver_failure(
    kct_esp_microcontrollers_esp_now_snapshot *information,
    esp_err_t result)
{
    information->state = KCT_ESP_MICROCONTROLLERS_ESP_NOW_ERROR;
    information->error = result;
    return result;
}

/// @brief Inspect Wi-Fi and ESP-NOW after chip and build checks have passed.
static esp_err_t kct_esp_microcontrollers_check_local_esp_now(
    kct_esp_microcontrollers_esp_now_snapshot *information)
{
    wifi_mode_t mode = WIFI_MODE_NULL;
    esp_err_t result = esp_wifi_get_mode(&mode);

    if(result == ESP_ERR_WIFI_NOT_INIT) {
        information->state =
            KCT_ESP_MICROCONTROLLERS_ESP_NOW_WIFI_UNINITIALISED;
        return ESP_OK;
    }

    if(result != ESP_OK) {
        return kct_esp_microcontrollers_esp_now_driver_failure(
            information, result);
    }

    if(mode == WIFI_MODE_NULL) {
        information->state =
            KCT_ESP_MICROCONTROLLERS_ESP_NOW_WIFI_STOPPED;
        return ESP_OK;
    }

    // A selected Wi-Fi mode does not prove that Wi-Fi was started.
    uint8_t channel = 0u;
    wifi_second_chan_t second_channel = WIFI_SECOND_CHAN_NONE;
    result = esp_wifi_get_home_channel(&channel, &second_channel);
    if(result == ESP_ERR_WIFI_NOT_STARTED) {
        information->state =
            KCT_ESP_MICROCONTROLLERS_ESP_NOW_WIFI_STOPPED;
        return ESP_OK;
    }

    if(result == ESP_ERR_WIFI_NOT_INIT) {
        // Another task may stop Wi-Fi while this check is running.
        information->state =
            KCT_ESP_MICROCONTROLLERS_ESP_NOW_WIFI_UNINITIALISED;
        return ESP_OK;
    }

    if(result != ESP_OK) {
        return kct_esp_microcontrollers_esp_now_driver_failure(
            information, result);
    }

    // This query reports NOT_INIT even when there are no registered peers.
    esp_now_peer_num_t peers = {0};
    result = esp_now_get_peer_num(&peers);
    if(result == ESP_ERR_ESPNOW_NOT_INIT) {
        information->state =
            KCT_ESP_MICROCONTROLLERS_ESP_NOW_UNINITIALISED;
        return ESP_OK;
    }

    if(result != ESP_OK) {
        return kct_esp_microcontrollers_esp_now_driver_failure(
            information, result);
    }

    information->peer_count = peers.total_num;
    information->state = KCT_ESP_MICROCONTROLLERS_ESP_NOW_ACTIVE;

    return ESP_OK;
}

/// @brief Inspect ESP-NOW without starting Wi-Fi or changing its state.
esp_err_t kct_esp_microcontrollers_inspect_esp_now(
    kct_esp_microcontrollers_esp_now_snapshot *information)
{
    if(information == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    memset(information, 0, sizeof(*information));
    information->state = KCT_ESP_MICROCONTROLLERS_ESP_NOW_DISABLED;

    // Use the actual chip, not the name of a configured board.
    esp_chip_info_t chip = {0};
    esp_chip_info(&chip);
    if((chip.features & CHIP_FEATURE_WIFI_BGN) == 0u) {
        information->state =
            KCT_ESP_MICROCONTROLLERS_ESP_NOW_NO_WIFI;
        return ESP_OK;
    }

    return kct_esp_microcontrollers_check_local_esp_now(information);
}

// End of file.
