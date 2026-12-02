///
/// @file kct_display_controllers_rgb_disabled.c
///
/// @brief An unavailable display backend reports a clear error.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

// This file is compiled only when its hardware transport is excluded.
// Returning a clear error preserves the same application-facing API.

#include "kct_display_controllers_rgb.h"
#include "kct_display_controllers_st7701s.h"
#include "kct_display_controllers_st7262.h"

/// @brief Validate RGB timing, wiring, reserved pins and pin sharing.
bool kct_display_controllers_rgb_validate_configuration(
    const kct_display_controllers_configuration *configuration __attribute__((
        unused)))
{
        return false;
}

esp_err_t kct_display_controllers_rgb_initialize(
        kct_display_controllers *display __attribute__((unused)))
{
    return ESP_ERR_NOT_SUPPORTED;
}

/// @brief Send a nine-bit ST7701S command followed by data frames.
esp_err_t kct_display_controllers_st7701s_write_command(
    kct_display_controllers *display __attribute__((unused)),
        uint8_t command __attribute__((unused)),
    const uint8_t *data_bytes __attribute__((unused)),
        size_t data_size __attribute__((unused)))
{
    return ESP_ERR_NOT_SUPPORTED;
}

/// @brief Create and initialise the RGB panel with the supplied pixel timing.
esp_err_t kct_display_controllers_rgb_start(
    kct_display_controllers *display __attribute__((unused)))
{
    return ESP_ERR_NOT_SUPPORTED;
}

esp_err_t kct_display_controllers_rgb_write_pixel(
    kct_display_controllers *display __attribute__((unused)),
        uint16_t pixel_x __attribute__((unused)),
        uint16_t pixel_y __attribute__((unused)),
        uint16_t pixel_colour __attribute__((unused)))
{
    return ESP_ERR_NOT_SUPPORTED;
}

/// @brief Reject direct RGB framebuffer fills when the backend is unavailable.
esp_err_t kct_display_controllers_rgb_fill_rectangle(
    kct_display_controllers *display __attribute__((unused)),
        uint16_t start_x __attribute__((unused)),
        uint16_t start_y __attribute__((unused)),
    uint16_t end_x __attribute__((unused)),
        uint16_t end_y __attribute__((unused)),
        uint16_t pixel_colour __attribute__((unused)))
{
    return ESP_ERR_NOT_SUPPORTED;
}

/// @brief Turn off the backlight and release RGB panel resources.
esp_err_t kct_display_controllers_rgb_deinitialize(
        kct_display_controllers *display __attribute__((unused)))
{
    return ESP_ERR_NOT_SUPPORTED;
}

esp_err_t kct_display_controllers_st7262_write_command(
    kct_display_controllers *display __attribute__((unused)),
        uint8_t register_address __attribute__((unused)),
    const uint8_t *data_bytes __attribute__((unused)),
        size_t data_size __attribute__((unused)))
{
    return ESP_ERR_NOT_SUPPORTED;
}

/// @brief Explicitly reject a controller whose RGB backend is excluded.
esp_err_t kct_display_controllers_st7701s_initialize(
    kct_display_controllers *display __attribute__((unused)))
{
    return ESP_ERR_NOT_SUPPORTED;
}

/// @brief Require RGB scanout with an ST7701S startup table.
esp_err_t kct_display_controllers_st7701s_validate_configuration(
    const kct_display_controllers_configuration *configuration __attribute__((
        unused)))
{
    return ESP_ERR_NOT_SUPPORTED;
}


/// @brief Explicitly reject a controller whose RGB backend is excluded.
esp_err_t kct_display_controllers_st7262_initialize(
    kct_display_controllers *display __attribute__((unused)))
{
    return ESP_ERR_NOT_SUPPORTED;
}

/// @brief Require ST7262 RGB scanout and one-byte register writes.
esp_err_t kct_display_controllers_st7262_validate_configuration(
    const kct_display_controllers_configuration *configuration __attribute__((
        unused)))
{
    return ESP_ERR_NOT_SUPPORTED;
}

// End of file.
