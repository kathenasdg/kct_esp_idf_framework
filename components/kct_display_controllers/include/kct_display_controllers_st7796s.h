///
/// @file kct_display_controllers_st7796s.h
///
/// @brief Private ST7796S controller operations.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once

#include "kct_display_controllers.h"

/// @brief Validate the ST7796S software or four-wire SPI transport.
esp_err_t kct_display_controllers_st7796s_validate_configuration(
    const kct_display_controllers_configuration *configuration);

/// @brief Initialise ST7796S with the panel table or the DCS defaults.
esp_err_t kct_display_controllers_st7796s_initialize(
    kct_display_controllers *display);

/// @brief Update the ST7796S memory orientation register.
esp_err_t kct_display_controllers_st7796s_set_rotation(
    kct_display_controllers *display,
    kct_display_controllers_rotation rotation);

// End of file.
