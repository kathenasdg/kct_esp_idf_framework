///
/// @file kct_display_controllers_ili6485.h
///
/// @brief Private ILI6485 controller operations.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once

#include "kct_display_controllers.h"

/// @brief Restrict ILI6485 configuration to its supported serial protocol.
esp_err_t kct_display_controllers_ili6485_validate_configuration(
    const kct_display_controllers_configuration *configuration);

/// @brief Send the required ILI6485 panel startup sequence.
esp_err_t kct_display_controllers_ili6485_initialize(
    kct_display_controllers *display);

// End of file.
