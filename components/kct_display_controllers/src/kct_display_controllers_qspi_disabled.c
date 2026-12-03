///
/// @file kct_display_controllers_qspi_disabled.c
///
/// @brief An unavailable display backend reports a clear error.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

// This file is compiled only when its hardware transport is excluded.
// Returning a clear error preserves the same application-facing API.

#include "kct_display_controllers_qspi.h"

/// @brief Acquire QSPI GPIOs, bus and device, then prepare DMA storage.
esp_err_t kct_display_controllers_qspi_initialize(
        kct_display_controllers *display __attribute__((unused)))
{
    return ESP_ERR_NOT_SUPPORTED;
}

esp_err_t kct_display_controllers_qspi_deinitialize(
        kct_display_controllers *display __attribute__((unused)))
{
    return ESP_ERR_NOT_SUPPORTED;
}

/// @brief Write a QSPI command and its optional payload.
esp_err_t kct_display_controllers_qspi_write_command(
    kct_display_controllers *display __attribute__((unused)),
        uint8_t command __attribute__((unused)),
        const uint8_t *data_bytes __attribute__((unused)),
        size_t data_size __attribute__((unused)))
{
    return ESP_ERR_NOT_SUPPORTED;
}

esp_err_t kct_display_controllers_qspi_write_data(
    kct_display_controllers *display __attribute__((unused)),
        const uint8_t *data_bytes __attribute__((unused)),
        size_t data_size __attribute__((unused)))
{
    return ESP_ERR_NOT_SUPPORTED;
}

/// @brief Write a repeated RGB565 value through the four QSPI data lines.
esp_err_t kct_display_controllers_qspi_fill_pixels(
    kct_display_controllers *display __attribute__((unused)),
        uint16_t pixel_colour __attribute__((unused)),
        uint32_t pixel_count __attribute__((unused)))
{
    return ESP_ERR_NOT_SUPPORTED;
}
esp_err_t kct_display_controllers_qspi_write_rgb565(
    kct_display_controllers *display __attribute__((unused)),
        const uint16_t *pixel_colours __attribute__((unused)),
        size_t pixel_count __attribute__((unused)))
{
    return ESP_ERR_NOT_SUPPORTED;
}

/// @brief Reserve two internal DMA buffers for fast QSPI pixel transfers.
esp_err_t kct_display_controllers_qspi_prepare_fast_buffers(
    kct_display_controllers *display __attribute__((unused)))
{
    return ESP_ERR_NOT_SUPPORTED;
}

void kct_display_controllers_qspi_release_fast_buffers(
    kct_display_controllers *display __attribute__((unused)))
{
    // No QSPI buffers exist when this transport is excluded.
}

esp_err_t kct_display_controllers_qspi_async_validate(
    kct_display_controllers *display __attribute__((unused)),
    const uint8_t *wire_pixels __attribute__((unused)), size_t wire_bytes __attribute__((unused)))
{
    return ESP_ERR_NOT_SUPPORTED;
}

esp_err_t kct_display_controllers_qspi_async_submit(
    kct_display_controllers *display __attribute__((unused)),
    const uint8_t *wire_pixels __attribute__((unused)), size_t wire_bytes __attribute__((unused)),
    kct_display_controllers_transfer *transfer __attribute__((unused)))
{
    return ESP_ERR_NOT_SUPPORTED;
}

esp_err_t kct_display_controllers_qspi_async_wait(
    kct_display_controllers *display __attribute__((unused)),
    TickType_t timeout_ticks __attribute__((unused)))
{
    return ESP_ERR_NOT_SUPPORTED;
}

// End of file.
