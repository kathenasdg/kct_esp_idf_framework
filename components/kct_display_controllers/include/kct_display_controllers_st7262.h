///
/// @file kct_display_controllers_st7262.h
///
/// @brief Private ST7262 register-write interface for parallel RGB panels.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once

#include "kct_display_controllers.h"

/// @brief Send one 16-clock ST7262 register/value frame before RGB scanout.
/// @note Each register write uses a seven-bit address and one value byte.
esp_err_t kct_display_controllers_st7262_write_command(
    kct_display_controllers *display, uint8_t register_address,
    const uint8_t *data_bytes, size_t data_size);

/// @brief Run the supplied ST7262 panel startup sequence.
esp_err_t kct_display_controllers_st7262_initialize(
    kct_display_controllers *display);

/// @brief Require RGB scanout with one-byte ST7262 register commands.
esp_err_t kct_display_controllers_st7262_validate_configuration(
    const kct_display_controllers_configuration *configuration);

// End of file.
