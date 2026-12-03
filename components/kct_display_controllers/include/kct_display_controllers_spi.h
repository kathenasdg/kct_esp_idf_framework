///
/// @file kct_display_controllers_spi.h
///
/// @brief Private hardware four-pin SPI transport for ST7796S displays.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once

#include "kct_display_controllers.h"

/// @brief Acquire four-wire SPI GPIO, bus and device resources.
esp_err_t kct_display_controllers_spi_initialize(
    kct_display_controllers *display);

/// @brief Release four-wire SPI resources and return GPIOs to reset state.
esp_err_t kct_display_controllers_spi_deinitialize(
    kct_display_controllers *display);

/// @brief Send a four-wire SPI command and optional borrowed data.
esp_err_t kct_display_controllers_spi_write_command(
    kct_display_controllers *display, uint8_t command,
    const uint8_t *data_bytes, size_t data_size);

/// @brief Send data bytes with the four-wire SPI D/C line in data mode.
esp_err_t kct_display_controllers_spi_write_data(
    kct_display_controllers *display,
    const uint8_t *data_bytes, size_t data_size);

/// @brief Repeat RGB565 pixels on the four-wire SPI data line.
esp_err_t kct_display_controllers_spi_fill_pixels(
    kct_display_controllers *display,
    uint16_t pixel_colour, uint32_t pixel_count);

/// @brief Convert native RGB565 directly into the hardware SPI DMA buffer.
esp_err_t kct_display_controllers_spi_write_rgb565(
    kct_display_controllers *display, const uint16_t *pixels, size_t count);

/// @brief Validate a single native DMA payload before changing the display window.
esp_err_t kct_display_controllers_spi_async_validate(kct_display_controllers *display,
    const uint8_t *wire_pixels, size_t wire_bytes);

/// @brief Queue a pixel payload after RAMWR; the display mutex must be held.
esp_err_t kct_display_controllers_spi_async_submit(kct_display_controllers *display,
    const uint8_t *wire_pixels, size_t wire_bytes, kct_display_controllers_transfer *transfer);

/// @brief Collect the queued payload while holding the display mutex.
esp_err_t kct_display_controllers_spi_async_wait(kct_display_controllers *display,
    TickType_t timeout_ticks);

// End of file.
