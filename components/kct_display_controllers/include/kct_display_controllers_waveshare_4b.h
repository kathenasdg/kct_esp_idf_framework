///
/// @file kct_display_controllers_waveshare_4b.h
///
/// @brief Waveshare ESP32-S3-Touch-LCD-4B specific RGB display wiring.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once

#include "kct_display_controllers.h"

/// @brief Prepare a complete ST7701S RGB configuration for Waveshare 4B.
/// @details The TCA9554 is shared with touch reset and speaker power.
/// The application must initialize it and retain it while the display runs.
/// Only the selected Waveshare 4B profile is accepted; no board guessing.
/// @param configuration Caller-owned settings populated on success.
/// @param expander Borrowed, already initialized TCA9554 instance.
/// @return ESP_OK or a strict selection/argument error.
esp_err_t kct_display_controllers_waveshare_4b_get_configuration(
    kct_display_controllers_configuration *configuration,
    kct_io_expanders_tca9554 *expander);

/// @brief Initialise the selected board panel and enable its backlight.
/// @details Uses the same validation and cleanup as the generic display
/// API, but supplies the manufacturer RGB timing and expander transport.
esp_err_t kct_display_controllers_waveshare_4b_initialize(
    kct_display_controllers *display,
    kct_io_expanders_tca9554 *expander);

// End of file.
