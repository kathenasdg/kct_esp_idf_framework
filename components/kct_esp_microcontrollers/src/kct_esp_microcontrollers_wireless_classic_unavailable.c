///
/// @file kct_esp_microcontrollers_wireless_classic_unavailable.c
///
/// @brief Report Bluetooth CLASSIC as unavailable in this firmware.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include "kct_esp_microcontrollers_wireless_internal.h"

esp_err_t kct_esp_microcontrollers_check_bluetooth_classic(
    kct_esp_microcontrollers_wireless_information *information)
{
    if(information == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    kct_esp_microcontrollers_wireless_prepare(information, false,
        CHIP_FEATURE_BT);

    return ESP_OK;
}

// End of file.
