///
/// @file kct_esp_microcontrollers_wireless_wifi_unavailable.c
///
/// @brief Report Wi-Fi as omitted when the target cannot build its driver.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include "kct_esp_microcontrollers_wireless_internal.h"

esp_err_t kct_esp_microcontrollers_check_wifi(
    kct_esp_microcontrollers_wireless_information *information)
{
    if(information == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    kct_esp_microcontrollers_wireless_prepare(information, false,
        CHIP_FEATURE_WIFI_BGN);

    return ESP_OK;
}

// End of file.
