///
/// @file kct_esp_microcontrollers_wireless_classic.c
///
/// @brief Inspect the enabled Bluetooth CLASSIC controller.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include "kct_esp_microcontrollers_wireless_internal.h"

esp_err_t kct_esp_microcontrollers_check_bluetooth_classic(
    kct_esp_microcontrollers_wireless_information *information)
{
    return kct_esp_microcontrollers_wireless_check_bluetooth(information,
        CHIP_FEATURE_BT);
}

// End of file.
