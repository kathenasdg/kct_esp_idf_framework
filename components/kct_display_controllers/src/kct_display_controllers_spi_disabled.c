///
/// @file kct_display_controllers_spi_disabled.c
///
/// @brief An unavailable display backend reports a clear error.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

// This file is compiled only when its hardware transport is excluded.
// Returning a clear error preserves the same application-facing API.

#include "kct_display_controllers_spi.h"

/// @brief Acquire four-wire SPI pins, bus and device.
esp_err_t kct_display_controllers_spi_initialize(
        kct_display_controllers *display __attribute__((unused)))
{
    return ESP_ERR_NOT_SUPPORTED;
}

esp_err_t kct_display_controllers_spi_deinitialize(
        kct_display_controllers *display __attribute__((unused)))
{
    return ESP_ERR_NOT_SUPPORTED;
}

/// @brief Send a command with optional data bytes on four-wire SPI.
esp_err_t kct_display_controllers_spi_write_command(
        kct_display_controllers *display __attribute__((unused)),
    uint8_t command __attribute__((unused)),
        const uint8_t *data_bytes __attribute__((unused)),
        size_t data_size __attribute__((unused)))
{
    return ESP_ERR_NOT_SUPPORTED;
}

esp_err_t kct_display_controllers_spi_write_data(
        kct_display_controllers *display __attribute__((unused)),
    const uint8_t *data_bytes __attribute__((unused)),
        size_t data_size __attribute__((unused)))
{
    return ESP_ERR_NOT_SUPPORTED;
}

/// @brief Write repeated RGB565 pixel bytes using four-wire SPI.
esp_err_t kct_display_controllers_spi_fill_pixels(
        kct_display_controllers *display __attribute__((unused)),
    uint16_t pixel_colour __attribute__((unused)),
        uint32_t pixel_count __attribute__((unused)))
{
    return ESP_ERR_NOT_SUPPORTED;
}

esp_err_t kct_display_controllers_spi_write_rgb565(
    kct_display_controllers *display __attribute__((unused)),
    const uint16_t *pixels __attribute__((unused)),
    size_t count __attribute__((unused)))
{
    return ESP_ERR_NOT_SUPPORTED;
}

esp_err_t kct_display_controllers_spi_async_validate(
    kct_display_controllers *display __attribute__((unused)),
    const uint8_t *wire_pixels __attribute__((unused)), size_t wire_bytes __attribute__((unused)))
{
    return ESP_ERR_NOT_SUPPORTED;
}

esp_err_t kct_display_controllers_spi_async_submit(
    kct_display_controllers *display __attribute__((unused)),
    const uint8_t *wire_pixels __attribute__((unused)), size_t wire_bytes __attribute__((unused)),
    kct_display_controllers_transfer *transfer __attribute__((unused)))
{
    return ESP_ERR_NOT_SUPPORTED;
}

esp_err_t kct_display_controllers_spi_async_wait(
    kct_display_controllers *display __attribute__((unused)),
    TickType_t timeout_ticks __attribute__((unused)))
{
    return ESP_ERR_NOT_SUPPORTED;
}

// End of file.
