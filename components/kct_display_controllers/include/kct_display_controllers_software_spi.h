///
/// @file kct_display_controllers_software_spi.h
///
/// @brief Private software-SPI display transport API.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once

#include "kct_display_controllers.h"

/// @brief Prepare software SPI pins and leave the panel inactive.
esp_err_t kct_display_controllers_software_spi_initialize(
    kct_display_controllers *display);

/// @brief Reset owned software SPI GPIOs and leave the backlight disabled.
esp_err_t kct_display_controllers_software_spi_deinitialize(
    kct_display_controllers *display);

/// @brief Send a command and payload under one chip-select assertion.
esp_err_t kct_display_controllers_software_spi_write_command(
    kct_display_controllers *display, uint8_t command,
    const uint8_t *data_bytes, size_t data_size);

/// @brief Send data bytes with the data/command line in data mode.
esp_err_t kct_display_controllers_software_spi_write_data(
    kct_display_controllers *display,
    const uint8_t *data_bytes, size_t data_size);

/// @brief Repeat RGB565 pixel bytes using software SPI.
esp_err_t kct_display_controllers_software_spi_fill(
    kct_display_controllers *display,
    uint16_t pixel_colour, uint32_t pixel_count);

// End of file.
