///
/// @file kct_display_controllers_st7701s.h
///
/// @brief Private ST7701S chip framing and initialization API.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once

#include "kct_display_controllers.h"

/// @brief Run the ST7701S panel-specific startup sequence.
esp_err_t kct_display_controllers_st7701s_initialize(
    kct_display_controllers *display);

/// @brief Send nine-bit ST7701S command and data frames before RGB scanout.
esp_err_t kct_display_controllers_st7701s_write_command(
    kct_display_controllers *display, uint8_t command,
    const uint8_t *data_bytes, size_t data_size);

/// @brief Require ST7701S RGB scanout with panel-provided timing and commands.
esp_err_t kct_display_controllers_st7701s_validate_configuration(
    const kct_display_controllers_configuration *configuration);

// End of file.
