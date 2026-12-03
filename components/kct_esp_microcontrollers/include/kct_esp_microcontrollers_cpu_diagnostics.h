///
/// @file kct_esp_microcontrollers_cpu_diagnostics.h
///
/// @brief Interval CPU utilisation by core.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

/// @brief Caller-owned baseline. Zero-initialize before sampling from one task.
typedef struct {
    uint64_t total_runtime;
    uint64_t idle_runtime[2];
    uint16_t busy_permille[2];
    uint8_t core_count;
    bool initialized;
    bool interval_valid;
} kct_esp_microcontrollers_cpu_diagnostics;

/// @brief Capture the idle task runtime for each core and compute interval load.
/// @details First successful sample establishes a baseline (interval_valid is false).
/// Subsequent samples report busy time in parts per thousand, not task affinity.
/// Sample at intervals of around one second, from a single task; never from an ISR.
/// Requires FreeRTOS trace facility and runtime statistics. Disabled builds return
/// ESP_ERR_NOT_SUPPORTED. On counter wrap or an inconsistent snapshot, rebaseline.
esp_err_t kct_esp_microcontrollers_sample_cpu_diagnostics(
    kct_esp_microcontrollers_cpu_diagnostics *diagnostics);

// End of file.
