///
/// @file kct_display_controllers_chip.h
///
/// @brief Private per-controller startup, validation and rotation API.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once

#include "kct_display_controllers.h"

/// @brief Validate the requested chip, bus and panel command requirements.
esp_err_t kct_display_controllers_chip_validate_configuration(
    const kct_display_controllers_configuration *configuration);

/// @brief Run the selected chip's startup after preparing the transport.
esp_err_t kct_display_controllers_chip_initialize(
    kct_display_controllers *display);

/// @brief Apply a supported rotation to the selected controller chip.
esp_err_t kct_display_controllers_chip_set_rotation(
    kct_display_controllers *display,
    kct_display_controllers_rotation rotation);

/// @brief Send caller-owned startup commands without retaining their buffers.
esp_err_t kct_display_controllers_chip_run_initialization_table(
    kct_display_controllers *display);

// End of file.
