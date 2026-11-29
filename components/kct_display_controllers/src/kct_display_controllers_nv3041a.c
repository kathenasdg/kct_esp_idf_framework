///
/// @file kct_display_controllers_nv3041a.c
///
/// @brief NV3041A panel-specific startup and rotation.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///
#include "kct_display_controllers_nv3041a.h"
#include "kct_display_controllers_chip.h"
#include "kct_display_controllers_protocol.h"

/// @brief Validate NV3041A bus and controller-specific startup rules.
esp_err_t kct_display_controllers_nv3041a_validate_configuration(
    const kct_display_controllers_configuration *configuration)
{
    if(configuration == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if(configuration->bus != KCT_DISPLAY_CONTROLLERS_BUS_QSPI &&
        configuration->bus != KCT_DISPLAY_CONTROLLERS_BUS_SOFTWARE_SPI) {
        return ESP_ERR_NOT_SUPPORTED;
    }

    if(configuration->bus == KCT_DISPLAY_CONTROLLERS_BUS_QSPI &&
        (configuration->rotation == KCT_DISPLAY_CONTROLLERS_ROTATION_NINETY ||
         configuration->rotation ==
             KCT_DISPLAY_CONTROLLERS_ROTATION_TWO_HUNDRED_SEVENTY)) {
        return ESP_ERR_NOT_SUPPORTED;
    }

    return ESP_OK;
}

/// @brief Initialise NV3041A with the JC4827W543C panel's register setup.
/// @note Match the JC4827W543C 480x272 NV3041A reference register table;
///       the gate, power, and gamma tuning are specific to this glass.
static esp_err_t kct_display_controllers_nv3041a_default_initialize(
        kct_display_controllers *display)
{
    static const uint8_t register_commands[][2] = {
        {0xFFu, 0xA5u},
        {0x36u, 0xC0u},
        {0x3Au, 0x01u},
        {0x41u, 0x03u},
        {0x44u, 0x15u},
        {0x45u, 0x15u},
        {0x7Du, 0x03u},
        {0xC1u, 0xABu},
        {0xC2u, 0x17u},
        {0xC3u, 0x10u},
        {0xC6u, 0x3Au},
        {0xC7u, 0x25u},
        {0xC8u, 0x11u},
        {0x7Au, 0x49u},
        {0x6Fu, 0x2Fu},
        {0x78u, 0x4Bu},
        {0xC9u, 0x00u},
        {0x67u, 0x33u},
        {0x51u, 0x4Bu},
        {0x52u, 0x7Cu},
        {0x53u, 0x1Cu},
        {0x54u, 0x77u},
        {0x46u, 0x0Au},
        {0x47u, 0x2Au},
        {0x48u, 0x0Au},
        {0x49u, 0x1Au},
        {0x56u, 0x43u},
        {0x57u, 0x42u},
        {0x58u, 0x3Cu},
        {0x59u, 0x64u},
        {0x5Au, 0x41u},
        {0x5Bu, 0x3Cu},
        {0x5Cu, 0x02u},
        {0x5Du, 0x3Cu},
        {0x5Eu, 0x1Fu},
        {0x60u, 0x80u},
        {0x61u, 0x3Fu},
        {0x62u, 0x21u},
        {0x63u, 0x07u},
        {0x64u, 0xE0u},
        {0x65u, 0x01u},
        {0xCAu, 0x20u},
        {0xCBu, 0x52u},
        {0xCCu, 0x10u},
        {0xCDu, 0x42u},
        {0xD0u, 0x20u},
        {0xD1u, 0x52u},
        {0xD2u, 0x10u},
        {0xD3u, 0x42u},
        {0xD4u, 0x0Au},
        {0xD5u, 0x32u},
        {0x80u, 0x04u},
        {0xA0u, 0x00u},
        {0x81u, 0x07u},
        {0xA1u, 0x05u},
        {0x82u, 0x06u},
        {0xA2u, 0x04u},
        {0x86u, 0x2Cu},
        {0xA6u, 0x2Au},
        {0x87u, 0x46u},
        {0xA7u, 0x44u},
        {0x83u, 0x39u},
        {0xA3u, 0x39u},
        {0x84u, 0x3Au},
        {0xA4u, 0x3Au},
        {0x85u, 0x3Fu},
        {0xA5u, 0x3Fu},
        {0x88u, 0x08u},
        {0xA8u, 0x08u},
        {0x89u, 0x0Fu},
        {0xA9u, 0x0Fu},
        {0x8Au, 0x17u},
        {0xAAu, 0x17u},
        {0x8Bu, 0x10u},
        {0xABu, 0x10u},
        {0x8Cu, 0x16u},
        {0xACu, 0x16u},
        {0x8Du, 0x14u},
        {0xADu, 0x14u},
        {0x8Eu, 0x11u},
        {0xAEu, 0x11u},
        {0x8Fu, 0x14u},
        {0xAFu, 0x14u},
        {0x90u, 0x06u},
        {0xB0u, 0x06u},
        {0x91u, 0x0Fu},
        {0xB1u, 0x0Fu},
        {0x92u, 0x16u},
        {0xB2u, 0x16u},
        {0xFFu, 0x00u},
    };
    for(size_t register_index = 0u; register_index <
        sizeof(register_commands) / sizeof( register_commands[0]);
        ++register_index) {
        // Override the orientation register to match the selected 0/180
        // rotation.
        uint8_t value = register_commands[register_index][0] == 0x36u &&
            display->configuration.rotation ==
                KCT_DISPLAY_CONTROLLERS_ROTATION_ONE_HUNDRED_EIGHTY
            ? 0x00u : register_commands[register_index][1];

        esp_err_t operation_result =
            kct_display_controllers_protocol_write_command(display,
            register_commands[register_index][0], &value, 1u);

        if(operation_result != ESP_OK) {
            return operation_result;
        }
    }

    esp_err_t operation_result =
        kct_display_controllers_protocol_write_command(display,
        0x11u, NULL, 0u);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    kct_display_controllers_protocol_delay(120u);
    operation_result = kct_display_controllers_protocol_write_command(display,
        0x29u, NULL,
        0u);
    if(operation_result != ESP_OK) {
        return operation_result;
    }
    kct_display_controllers_protocol_delay(100u);

    return ESP_OK;
}

/// @brief Initialise the NV3041A from its panel startup table.
esp_err_t kct_display_controllers_nv3041a_initialize(
    kct_display_controllers *display)
{
    if(display->configuration.initialization_command_count > 0u) {
        return kct_display_controllers_chip_run_initialization_table(display);
    }

    if(display->configuration.bus != KCT_DISPLAY_CONTROLLERS_BUS_QSPI) {
        return ESP_ERR_NOT_SUPPORTED;
    }
    return kct_display_controllers_nv3041a_default_initialize(display);
}

/// @brief NV3041A supports only zero and 180 degree orientation.
esp_err_t kct_display_controllers_nv3041a_set_rotation(
    kct_display_controllers *display,
    kct_display_controllers_rotation rotation)
{
    if(rotation == KCT_DISPLAY_CONTROLLERS_ROTATION_NINETY ||
        rotation == KCT_DISPLAY_CONTROLLERS_ROTATION_TWO_HUNDRED_SEVENTY) {
        return ESP_ERR_NOT_SUPPORTED;
    }

    const uint8_t memory_access_control =
        rotation == KCT_DISPLAY_CONTROLLERS_ROTATION_ZERO
        ? 0xC0u : 0x00u;
    return kct_display_controllers_protocol_write_command(display, 0x36u,
        &memory_access_control, 1u);
}


// End of file.
