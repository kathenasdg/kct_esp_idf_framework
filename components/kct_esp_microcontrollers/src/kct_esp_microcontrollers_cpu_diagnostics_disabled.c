///
/// @file kct_esp_microcontrollers_cpu_diagnostics_disabled.c
///
/// @brief Unavailable CPU runtime statistics.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <stddef.h>

#include "kct_esp_microcontrollers_cpu_diagnostics.h"

esp_err_t kct_esp_microcontrollers_sample_cpu_diagnostics(
    kct_esp_microcontrollers_cpu_diagnostics *diagnostics)
{
    if(diagnostics == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    *diagnostics = (kct_esp_microcontrollers_cpu_diagnostics){0};

    return ESP_ERR_NOT_SUPPORTED;
}

// End of file.
