///
/// @file kct_display_controllers_co5300.h
///
/// @brief Private CO5300 controller operations.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once

#include "kct_display_controllers.h"

/// @brief Require a valid QSPI panel command table for CO5300.
esp_err_t kct_display_controllers_co5300_validate_configuration(
    const kct_display_controllers_configuration *configuration);

/// @brief Send the CO5300 panel-provided initialisation commands.
esp_err_t kct_display_controllers_co5300_initialize(
    kct_display_controllers *display);

// End of file.
