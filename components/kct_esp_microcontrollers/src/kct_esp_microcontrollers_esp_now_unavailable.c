///
/// @file kct_esp_microcontrollers_esp_now_unavailable.c
///
/// @brief ESP-NOW readiness when native Wi-Fi is absent from this build.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <string.h>

#include "kct_esp_microcontrollers.h"

/// @brief Report driver unavailability without touching Wi-Fi hardware.
/// @details Firmware may omit Wi-Fi even on a chip with Wi-Fi capability.
esp_err_t kct_esp_microcontrollers_inspect_esp_now(
    kct_esp_microcontrollers_esp_now_snapshot *information)
{
    if(information == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    memset(information, 0, sizeof(*information));
    information->state = KCT_ESP_MICROCONTROLLERS_ESP_NOW_DISABLED;

    return ESP_OK;
}

// End of file.
