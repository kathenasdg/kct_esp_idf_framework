///
/// @file kct_esp_microcontrollers_wireless_bluetooth.c
///
/// @brief Read Bluetooth controller state for compiled radio modes.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include "esp_bt.h"

#include "kct_esp_microcontrollers_wireless_internal.h"

/// @brief Inspect controller state for a Bluetooth mode built in this image.
/// @details An uninitialised or stopped controller is a known state, not a
/// failure. No Bluetooth stack is started by this query.
esp_err_t kct_esp_microcontrollers_wireless_check_bluetooth(
    kct_esp_microcontrollers_wireless_information *information,
    uint32_t feature)
{
    if(information == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    kct_esp_microcontrollers_wireless_prepare(information, true, feature);
    if(!information->chip_has_hardware) {
        return ESP_OK;
    }
    esp_bt_controller_status_t status = esp_bt_controller_get_status();
    if(status == ESP_BT_CONTROLLER_STATUS_ENABLED) {
        information->status =
            KCT_ESP_MICROCONTROLLERS_WIRELESS_CONTROLLER_ENABLED;
    } else if(status == ESP_BT_CONTROLLER_STATUS_INITED) {
        information->status = KCT_ESP_MICROCONTROLLERS_WIRELESS_NOT_STARTED;
    } else {
        information->status =
            KCT_ESP_MICROCONTROLLERS_WIRELESS_NOT_INITIALISED;
    }

    return ESP_OK;
}

// End of file.
