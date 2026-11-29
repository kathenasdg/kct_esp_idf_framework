///
/// @file kct_esp_microcontrollers_wireless_disabled.c
///
/// @brief Read-only wireless reports when radio checks are omitted.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///


#include <string.h>
#include "kct_esp_microcontrollers.h"

/// @brief Disabled builds report no driver without probing or starting it.
static esp_err_t kct_check_disabled(
    kct_esp_microcontrollers_wireless_information *information)
{
    if(information == NULL) return ESP_ERR_INVALID_ARG;
    memset(information, 0, sizeof(*information));
    information->status = KCT_ESP_MICROCONTROLLERS_WIRELESS_NOT_BUILT;
    return ESP_OK;
}

esp_err_t kct_esp_microcontrollers_check_wifi(
    kct_esp_microcontrollers_wireless_information *information)
{
    return kct_check_disabled(information);
}

esp_err_t kct_esp_microcontrollers_check_bluetooth_classic(
    kct_esp_microcontrollers_wireless_information *information)
{
    return kct_check_disabled(information);
}

esp_err_t kct_esp_microcontrollers_check_bluetooth_ble(
    kct_esp_microcontrollers_wireless_information *information)
{
    return kct_check_disabled(information);
}

const char *kct_esp_microcontrollers_get_wireless_status_name(
    kct_esp_microcontrollers_wireless_status status)
{
    if(status == KCT_ESP_MICROCONTROLLERS_WIRELESS_NOT_BUILT) {
        return "Not included in this build";
    }

    return "Unavailable";
}

/// @brief Return a disabled result when all wireless checks are omitted.
esp_err_t kct_esp_microcontrollers_inspect_esp_now(
    kct_esp_microcontrollers_esp_now_snapshot *snapshot)
{
    if(snapshot == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    memset(snapshot, 0, sizeof(*snapshot));
    snapshot->state = KCT_ESP_MICROCONTROLLERS_ESP_NOW_DISABLED;

    return ESP_OK;
}

// End of file.
