///
/// @file kct_display_controllers_rgb.h
///
/// @brief Private RGB scanout and lifecycle API for RGB LCD controllers.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once

#include "kct_display_controllers.h"

/// @brief Check RGB clock, timing, controller wiring and pin ownership.
bool kct_display_controllers_rgb_validate_configuration(
    const kct_display_controllers_configuration *configuration);

/// @brief Prepare the RGB panel's serial control pins and reset levels.
esp_err_t kct_display_controllers_rgb_initialize(
    kct_display_controllers *display);

/// @brief Start the RGB scanout driver after the chip startup sequence.
esp_err_t kct_display_controllers_rgb_start(
    kct_display_controllers *display);

/// @brief Draw one RGB565 pixel in the panel framebuffer.
esp_err_t kct_display_controllers_rgb_write_pixel(
    kct_display_controllers *display, uint16_t pixel_x,
    uint16_t pixel_y, uint16_t pixel_colour);

/// @brief Fill a rectangle directly in the driver-owned RGB framebuffer.
esp_err_t kct_display_controllers_rgb_fill_rectangle(
    kct_display_controllers *display, uint16_t start_x, uint16_t start_y,
    uint16_t end_x, uint16_t end_y, uint16_t pixel_colour);

/// @brief Stop RGB scanout, turn off the backlight and release serial pins.
esp_err_t kct_display_controllers_rgb_deinitialize(
    kct_display_controllers *display);

// End of file.
