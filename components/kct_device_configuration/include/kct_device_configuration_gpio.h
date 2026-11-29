///
/// @file kct_device_configuration_gpio.h
///
/// @brief Shared declarative GPIO validity checks for KCT device profiles.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once

#include "driver/gpio.h"

#include <stdbool.h>

/// @brief Validate a GPIO number against the explicitly configured chip family.
/// @details GPIO_NUM_NC means no connection; output-only restrictions are
/// checked for known chips. This does not prove that a board actually routes
/// the GPIO to a connector.
/// @param gpio_number GPIO to check; GPIO_NUM_NC represents an absent optional
/// signal.
/// @param chip Configured chip name, or NULL for a conservative general range
/// check.
/// @param output_required Whether the signal must support output drive.
/// @return true only when the assignment is compatible with the declared chip.
bool kct_device_configuration_gpio_is_valid_for_chip(
    gpio_num_t gpio_number,
    const char *chip,
    bool output_required);

// End of file.
