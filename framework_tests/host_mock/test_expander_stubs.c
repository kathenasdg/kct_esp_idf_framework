///
/// @file test_expander_stubs.c
///
/// @brief Typed expander stubs used by unrelated display/touch regressions.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include "kct_io_expanders_tca9554.h"

/// @brief Preserve the existing direct-GPIO test path without hardware I2C.
esp_err_t kct_io_expanders_tca9554_set_level(
    kct_io_expanders_tca9554 *expander, uint8_t pin_number, bool high)
{
    if(expander == NULL || !expander->initialized || pin_number > 7u) {
        return ESP_ERR_INVALID_ARG;
    }

    if(high) {
        return ESP_OK;
    }

    return ESP_OK;
}

/// @brief Validate an expander output choice in the other controller tests.
esp_err_t kct_io_expanders_tca9554_set_output(
    kct_io_expanders_tca9554 *expander, uint8_t pin_number)
{
    if(expander == NULL || !expander->initialized || pin_number > 7u) {
        return ESP_ERR_INVALID_ARG;
    }

    return ESP_OK;
}

/// @brief Mark an already selected touch reset as handled by the board tests.
esp_err_t kct_io_expanders_tca9554_prepare_waveshare_gt911(
    kct_io_expanders_tca9554 *expander)
{
    if(expander == NULL || !expander->initialized) {
        return ESP_ERR_INVALID_ARG;
    }

    return ESP_OK;
}

// End of file.
