///
/// @file kct_esp_microcontrollers_wireless_internal.h
///
/// @brief Private common status preparation for local radio checks.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "kct_esp_microcontrollers.h"

/// @brief Initialise a caller-owned report and sample real chip features.
/// @details This never starts a radio. The driver implementation is chosen
/// by CMake before compilation, rather than by C preprocessor branches.
void kct_esp_microcontrollers_wireless_prepare(
    kct_esp_microcontrollers_wireless_information *information,
    bool included_in_build, uint32_t feature);

/// @brief Inspect a Bluetooth mode when the controller is compiled in.
/// @note This private function is only linked when at least one mode is built.
esp_err_t kct_esp_microcontrollers_wireless_check_bluetooth(
    kct_esp_microcontrollers_wireless_information *information,
    uint32_t feature);

// End of file.
