///
/// @file kct_display_controllers_st7796s.c
///
/// @brief ST7796S panel-specific startup and rotation.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///
#include "kct_display_controllers_st7796s.h"
#include "kct_display_controllers_chip.h"
#include "kct_display_controllers_protocol.h"

/// @brief Validate ST7796S bus and controller-specific startup rules.
esp_err_t kct_display_controllers_st7796s_validate_configuration(
    const kct_display_controllers_configuration *configuration)
{
    if(configuration == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if(configuration->bus != KCT_DISPLAY_CONTROLLERS_BUS_SOFTWARE_SPI &&
        configuration->bus != KCT_DISPLAY_CONTROLLERS_BUS_HARDWARE_SPI) {
        return ESP_ERR_NOT_SUPPORTED;
    }
    return ESP_OK;
}

/// @brief Return the ST7796S memory-access-control bits for rotation.
/// @note Unsupported rotations are rejected by shared validation first.
static uint8_t kct_display_controllers_st7796s_memory_access_control(
    kct_display_controllers_rotation rotation)
{
    switch (rotation) {
        case KCT_DISPLAY_CONTROLLERS_ROTATION_ZERO: return 0x48u;
        case KCT_DISPLAY_CONTROLLERS_ROTATION_NINETY: return 0x28u;
        case KCT_DISPLAY_CONTROLLERS_ROTATION_ONE_HUNDRED_EIGHTY: return 0x88u;
        case KCT_DISPLAY_CONTROLLERS_ROTATION_TWO_HUNDRED_SEVENTY: return 0xE8u;
        default: return 0x48u; // Rotation is validated by the caller.
    }
}

/// @brief Run the ST7796S default DCS startup over a supported SPI bus.
/// @note Panel-specific gamma, power and offsets may require a caller table.
static esp_err_t kct_display_controllers_st7796s_default_initialize(
    kct_display_controllers *display)
{
    uint8_t pixel_format = 0x55u; // 16-bit RGB565.
    uint8_t memory_access_control =
        kct_display_controllers_st7796s_memory_access_control(
            display->configuration.rotation);
    esp_err_t result = kct_display_controllers_protocol_write_command(display,
        0x01u, NULL, 0u);
    if(result != ESP_OK) {
        return result;
    }

    kct_display_controllers_protocol_delay(150u);

    result = kct_display_controllers_protocol_write_command(display, 0x11u,
        NULL, 0u);
    if(result != ESP_OK) {
        return result;
    }

    kct_display_controllers_protocol_delay(120u);

    result = kct_display_controllers_protocol_write_command(display, 0x3Au,
        &pixel_format, 1u);
    if(result != ESP_OK) {
        return result;
    }

    result = kct_display_controllers_protocol_write_command(display, 0x36u,
        &memory_access_control, 1u);
    if(result != ESP_OK) {
        return result;
    }

    result = kct_display_controllers_protocol_write_command(display, 0x29u,
        NULL, 0u);
    if(result == ESP_OK) {
        kct_display_controllers_protocol_delay(20u);
    }

    return result;
}

/// @brief Initialise the ST7796S from its panel startup table.
esp_err_t kct_display_controllers_st7796s_initialize(
    kct_display_controllers *display)
{
    if(display->configuration.initialization_command_count > 0u) {
        return kct_display_controllers_chip_run_initialization_table(display);
    }
    return kct_display_controllers_st7796s_default_initialize(display);
}

/// @brief Apply ST7796S MADCTL for the requested orientation.
esp_err_t kct_display_controllers_st7796s_set_rotation(
    kct_display_controllers *display,
    kct_display_controllers_rotation rotation)
{
    const uint8_t memory_access_control =
        kct_display_controllers_st7796s_memory_access_control(rotation);
    return kct_display_controllers_protocol_write_command(display, 0x36u,
        &memory_access_control, 1u);
}


// End of file.
