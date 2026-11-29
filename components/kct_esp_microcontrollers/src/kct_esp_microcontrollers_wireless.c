///
/// @file kct_esp_microcontrollers_wireless.c
///
/// @brief Shared local radio reporting without conditional compilation.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <string.h>

#include "kct_esp_microcontrollers_wireless_internal.h"

void kct_esp_microcontrollers_wireless_prepare(
    kct_esp_microcontrollers_wireless_information *information,
    bool included_in_build, uint32_t feature)
{
    memset(information, 0, sizeof(*information));
    information->included_in_build = included_in_build;
    esp_chip_info_t chip = {0};
    esp_chip_info(&chip);
    information->chip_has_hardware = (chip.features & feature) != 0u;
    information->status = KCT_ESP_MICROCONTROLLERS_WIRELESS_NOT_BUILT;
    if(included_in_build && !information->chip_has_hardware) {
        information->status = KCT_ESP_MICROCONTROLLERS_WIRELESS_NO_HARDWARE;
    } else if(included_in_build) {
        information->status =
            KCT_ESP_MICROCONTROLLERS_WIRELESS_NOT_INITIALISED;
    }
}

/// @brief Translate wireless driver state into a readable message.
const char *kct_esp_microcontrollers_get_wireless_status_name(
    kct_esp_microcontrollers_wireless_status status)
{
    switch(status) {
        case KCT_ESP_MICROCONTROLLERS_WIRELESS_NOT_BUILT:
            return "Not included in this build";
        case KCT_ESP_MICROCONTROLLERS_WIRELESS_NO_HARDWARE:
            return "No built-in radio of this type";
        case KCT_ESP_MICROCONTROLLERS_WIRELESS_NOT_INITIALISED:
            return "Not initialised";
        case KCT_ESP_MICROCONTROLLERS_WIRELESS_NOT_STARTED:
            return "Not started";
        case KCT_ESP_MICROCONTROLLERS_WIRELESS_CONTROLLER_ENABLED:
            return "Radio controller enabled";
        case KCT_ESP_MICROCONTROLLERS_WIRELESS_CHECK_FAILED:
            return "Driver check failed";
        default:
            return "Unknown";
    }
}

// End of file.
