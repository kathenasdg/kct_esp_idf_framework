///
/// @file kct_esp_microcontrollers_wireless_ble.c
///
/// @brief Inspect the enabled Bluetooth BLE controller.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include "kct_esp_microcontrollers_wireless_internal.h"

esp_err_t kct_esp_microcontrollers_check_bluetooth_ble(
    kct_esp_microcontrollers_wireless_information *information)
{
    return kct_esp_microcontrollers_wireless_check_bluetooth(information,
        CHIP_FEATURE_BLE);
}

// End of file.
