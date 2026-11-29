///
/// @file kct_device_configuration_display_controller_boards_build_config.h
///
/// @brief Declaration for the C profile generated from the selected
/// device YAML.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once

#include "kct_device_configuration_display_controllers.h"

/// @brief The generated display board uses the shared typed display profile.
typedef kct_device_configuration_profile
    kct_device_configuration_display_controller_boards_build_configuration;

/// @brief Immutable display profile object emitted by the host-side generator.
/// @note Its contents reflect the selected YAML at build time.
extern const
    kct_device_configuration_display_controller_boards_build_configuration
    kct_device_configuration_display_controller_boards_build_config;

// End of file.
