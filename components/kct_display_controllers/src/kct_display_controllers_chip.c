///
/// @file kct_display_controllers_chip.c
///
/// @brief Dispatches validation and setup to each display-controller chip.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///
#include "kct_display_controllers_chip.h"
#include "kct_display_controllers_protocol.h"
#include "kct_display_controllers_nv3041a.h"
#include "kct_display_controllers_ili6485.h"
#include "kct_display_controllers_st7701s.h"
#include "kct_display_controllers_st7796s.h"
#include "kct_display_controllers_st7262.h"
#include "kct_display_controllers_co5300.h"

/// @brief Execute a caller-supplied controller initialisation sequence.
/// @param display Display instance containing a borrowed initialisation table.
/// @return The first command-transfer error, or ESP_OK.
esp_err_t kct_display_controllers_chip_run_initialization_table(
        kct_display_controllers
        *display)
{
    esp_err_t operation_result;

    // Caller-owned command buffers are borrowed for startup only; they
    // are released by the caller after the common initialise path returns.
    for(size_t command_index = 0u; command_index <
        display->configuration.initialization_command_count;
        command_index++) {
        const kct_display_controllers_initialization_command
            *initialization_command =
            &display->configuration.initialization_commands[command_index];

        operation_result = kct_display_controllers_protocol_write_command(
            display,
            initialization_command->command,
            initialization_command->data_bytes,
            initialization_command->data_size);
        if(operation_result != ESP_OK) {
            return operation_result;
        }

        if(initialization_command->delay_after_milliseconds > 0u) {
            kct_display_controllers_protocol_delay(
                initialization_command->delay_after_milliseconds);
        }
    }

    return ESP_OK;
}

/// @brief Select chip-specific eligibility without touching hardware.
esp_err_t kct_display_controllers_chip_validate_configuration(
    const kct_display_controllers_configuration *configuration)
{
    switch(configuration->controller) {
        case KCT_DISPLAY_CONTROLLERS_CONTROLLER_NV3041A:
            return kct_display_controllers_nv3041a_validate_configuration(
                configuration);
        case KCT_DISPLAY_CONTROLLERS_CONTROLLER_ILI6485:
            return kct_display_controllers_ili6485_validate_configuration(
                configuration);
        case KCT_DISPLAY_CONTROLLERS_CONTROLLER_ST7701S:
            return kct_display_controllers_st7701s_validate_configuration(
                configuration);
        case KCT_DISPLAY_CONTROLLERS_CONTROLLER_ST7796S:
            return kct_display_controllers_st7796s_validate_configuration(
                configuration);
        case KCT_DISPLAY_CONTROLLERS_CONTROLLER_ST7262:
            return kct_display_controllers_st7262_validate_configuration(
                configuration);
        case KCT_DISPLAY_CONTROLLERS_CONTROLLER_CO5300:
            return kct_display_controllers_co5300_validate_configuration(
                configuration);
        default:
            return ESP_ERR_INVALID_ARG;
    }
}

/// @brief Run a chip's caller-supplied or built-in panel startup sequence.
esp_err_t kct_display_controllers_chip_initialize(
    kct_display_controllers *display)
{
    switch(display->configuration.controller) {
        case KCT_DISPLAY_CONTROLLERS_CONTROLLER_NV3041A:
            return kct_display_controllers_nv3041a_initialize(display);
        case KCT_DISPLAY_CONTROLLERS_CONTROLLER_ILI6485:
            return kct_display_controllers_ili6485_initialize(display);
        case KCT_DISPLAY_CONTROLLERS_CONTROLLER_ST7701S:
            return kct_display_controllers_st7701s_initialize(display);
        case KCT_DISPLAY_CONTROLLERS_CONTROLLER_ST7796S:
            return kct_display_controllers_st7796s_initialize(display);
        case KCT_DISPLAY_CONTROLLERS_CONTROLLER_ST7262:
            return kct_display_controllers_st7262_initialize(display);
        case KCT_DISPLAY_CONTROLLERS_CONTROLLER_CO5300:
            return kct_display_controllers_co5300_initialize(display);
        default:
            return ESP_ERR_NOT_SUPPORTED;
    }
}

/// @brief Apply a chip's rotation command without modifying geometry yet.
esp_err_t kct_display_controllers_chip_set_rotation(
    kct_display_controllers *display,
    kct_display_controllers_rotation rotation)
{
    switch(display->configuration.controller) {
        case KCT_DISPLAY_CONTROLLERS_CONTROLLER_NV3041A:
            return kct_display_controllers_nv3041a_set_rotation(display,
                rotation);
        case KCT_DISPLAY_CONTROLLERS_CONTROLLER_ST7796S:
            return kct_display_controllers_st7796s_set_rotation(display,
                rotation);
        case KCT_DISPLAY_CONTROLLERS_CONTROLLER_ST7701S:
        case KCT_DISPLAY_CONTROLLERS_CONTROLLER_ST7262:
        case KCT_DISPLAY_CONTROLLERS_CONTROLLER_CO5300:
            return rotation == KCT_DISPLAY_CONTROLLERS_ROTATION_ZERO
                ? ESP_OK : ESP_ERR_NOT_SUPPORTED;
        default:
            return ESP_ERR_NOT_SUPPORTED;
    }
}

// End of file.
