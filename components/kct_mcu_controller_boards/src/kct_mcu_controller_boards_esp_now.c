///
/// @file kct_mcu_controller_boards_esp_now.c
///
/// @brief Compare selected board ESP-NOW support with live driver readiness.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <string.h>

#include "kct_mcu_controller_boards.h"

/// @brief Keep configuration and runtime information separate.
esp_err_t kct_mcu_controller_boards_inspect_esp_now(
    kct_mcu_controller_boards_esp_now_snapshot *report)
{
    if(report == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    memset(report, 0, sizeof(*report));

    const kct_device_configuration_mcu_controller_boards_build_configuration
        *profile =
        kct_device_configuration_get_mcu_controller_boards_build_profile();
    if(profile == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    report->configured_support = profile->esp_now_support;

    // The profile only describes expected hardware. It must not claim
    // that Wi-Fi or ESP-NOW is running, even on a known ESP32-S3 board.
    return kct_esp_microcontrollers_inspect_esp_now(&report->runtime);
}

/// @brief Translate a YAML board capability into plain English.
const char *kct_mcu_controller_boards_describe_esp_now_support(
    kct_mcu_controller_boards_esp_now_support support)
{
    switch(support) {
        case KCT_MCU_CONTROLLER_BOARDS_ESP_NOW_AUTO:
            return "Check the running chip";
        case KCT_MCU_CONTROLLER_BOARDS_ESP_NOW_SUPPORTED:
            return "Supported by board";
        case KCT_MCU_CONTROLLER_BOARDS_ESP_NOW_NOT_SUPPORTED:
            return "Not supported by board";
        default:
            return "Unknown";
    }
}

// End of file.
