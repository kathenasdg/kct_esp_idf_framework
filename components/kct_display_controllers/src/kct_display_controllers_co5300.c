///
/// @file kct_display_controllers_co5300.c
///
/// @brief CO5300 panel-specific startup and rotation.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///
#include "kct_display_controllers_co5300.h"
#include "kct_display_controllers_chip.h"
#include "kct_display_controllers_protocol.h"

/// @brief Validate CO5300 bus and controller-specific startup rules.
esp_err_t kct_display_controllers_co5300_validate_configuration(
    const kct_display_controllers_configuration *configuration)
{
    if(configuration == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if(configuration->bus != KCT_DISPLAY_CONTROLLERS_BUS_QSPI ||
        configuration->color_inversion_enabled ||
        configuration->initialization_command_count == 0u ||
        configuration->rotation != KCT_DISPLAY_CONTROLLERS_ROTATION_ZERO) {
        return ESP_ERR_NOT_SUPPORTED;
    }
    return ESP_OK;
}

/// @brief Initialise the CO5300 from its panel startup table.
esp_err_t kct_display_controllers_co5300_initialize(
    kct_display_controllers *display)
{
    return kct_display_controllers_chip_run_initialization_table(display);
}


// End of file.
