///
/// @file kct_display_controllers_build_profile.c
///
/// @brief Converts the selected YAML display profile into a ready-to-use driver
/// configuration.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <string.h>

#include "kct_display_controllers.h"
#include "kct_device_configuration_display_controllers.h"

/// @brief Resolve a controller name supplied by the generated device profile.
static esp_err_t kct_display_controllers_profile_controller(
    const char *name,
    kct_display_controllers_controller *controller)
{
    if(name == NULL || controller == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if(strcmp(name, "NV3041A") == 0) {
        *controller = KCT_DISPLAY_CONTROLLERS_CONTROLLER_NV3041A;
    } else if(strcmp(name, "ST7796S") == 0) {
        *controller = KCT_DISPLAY_CONTROLLERS_CONTROLLER_ST7796S;
    } else {
        // RGB panels require additional timing and pin fields that are not in
        // the current display-board YAML schema. Never invent those settings.
        return ESP_ERR_NOT_SUPPORTED;
    }

    return ESP_OK;
}

/// @brief Convert the explicitly selected panel orientation into a driver enum.
static esp_err_t kct_display_controllers_profile_rotation(
    uint16_t degrees,
    kct_display_controllers_rotation *rotation)
{
    if(rotation == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    switch(degrees) {
        case 0u:
            *rotation = KCT_DISPLAY_CONTROLLERS_ROTATION_ZERO;
            break;
        case 90u:
            *rotation = KCT_DISPLAY_CONTROLLERS_ROTATION_NINETY;
            break;
        case 180u:
            *rotation = KCT_DISPLAY_CONTROLLERS_ROTATION_ONE_HUNDRED_EIGHTY;
            break;
        case 270u:
            *rotation = KCT_DISPLAY_CONTROLLERS_ROTATION_TWO_HUNDRED_SEVENTY;
            break;
        default:
            return ESP_ERR_INVALID_ARG;
    }

    return ESP_OK;
}

/// @brief Build display settings from the immutable YAML-generated profile.
esp_err_t kct_display_controllers_get_build_configuration(
    kct_display_controllers_configuration *configuration)
{
    if(configuration == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    const kct_device_configuration_profile *profile =
        kct_device_configuration_get_display_controller_boards_build_profile();

    if(profile == NULL || !profile->display_driver_supported ||
        !profile->display_gpio_mapping_complete ||
        profile->display_controller_name == NULL ||
        profile->display_interface == NULL ||
        profile->panel_width_pixels == 0u || profile->panel_height_pixels ==
            0u) {
        return ESP_ERR_NOT_SUPPORTED;
    }

    // The RGB serial wiring is on a shared I2C expander. A plain profile
    // initializer cannot safely own or silently create that shared device.
    if(profile->device_model ==
        KCT_DEVICE_CONFIGURATION_MODEL_WAVESHARE_ESP32_S3_TOUCH_LCD_4B) {
        return ESP_ERR_NOT_SUPPORTED;
    }

    kct_display_controllers_configuration prepared = {0};

    esp_err_t result = kct_display_controllers_profile_controller(
        profile->display_controller_name, &prepared.controller);
    if(result != ESP_OK) {
        return result;
    }

    result = kct_display_controllers_profile_rotation(
        profile->default_rotation, &prepared.rotation);
    if(result != ESP_OK) {
        return result;
    }

    if(strcmp(profile->display_interface, "QSPI") == 0) {
        prepared.bus = KCT_DISPLAY_CONTROLLERS_BUS_QSPI;

        if(prepared.controller != KCT_DISPLAY_CONTROLLERS_CONTROLLER_NV3041A ||
            profile->display_data_in_gpio_number < 0 ||
            profile->display_qspi_data2_gpio_number < 0 ||
            profile->display_qspi_data3_gpio_number < 0 ||
            profile->display_qspi_clock_frequency_hertz == 0u) {
            return ESP_ERR_NOT_SUPPORTED;
        }
    } else if(strcmp(profile->display_interface, "SPI") == 0 ||
        strcmp(profile->display_interface, "SPI4") == 0) {
        prepared.bus = strcmp(profile->display_interface, "SPI4") == 0 ?
            KCT_DISPLAY_CONTROLLERS_BUS_HARDWARE_SPI :
            KCT_DISPLAY_CONTROLLERS_BUS_SOFTWARE_SPI;

        if(profile->display_data_command_gpio_number < 0 ||
            prepared.controller != KCT_DISPLAY_CONTROLLERS_CONTROLLER_ST7796S ||
            (prepared.bus == KCT_DISPLAY_CONTROLLERS_BUS_HARDWARE_SPI &&
             (profile->display_qspi_clock_frequency_hertz < 1000000u ||
              profile->display_qspi_clock_frequency_hertz > 40000000u ||
              profile->display_qspi_host > 2u))) {
            return ESP_ERR_NOT_SUPPORTED;
        }
    } else {
        // An RGB profile needs timings and a full set of physical RGB pins.
        return ESP_ERR_NOT_SUPPORTED;
    }

    if(profile->display_chip_select_gpio_number < 0 ||
        profile->display_clock_gpio_number < 0 ||
        profile->display_data_out_gpio_number < 0) {
        return ESP_ERR_INVALID_ARG;
    }

    prepared.chip_select_gpio_number = profile->display_chip_select_gpio_number;
    prepared.clock_gpio_number = profile->display_clock_gpio_number;
    prepared.data_gpio_number = profile->display_data_out_gpio_number;
    prepared.data_command_gpio_number =
        profile->display_data_command_gpio_number;
    prepared.qspi_data1_gpio_number = profile->display_data_in_gpio_number;
    prepared.qspi_data2_gpio_number = profile->display_qspi_data2_gpio_number;
    prepared.qspi_data3_gpio_number = profile->display_qspi_data3_gpio_number;
    prepared.qspi_clock_frequency_hertz =
        profile->display_qspi_clock_frequency_hertz;
    prepared.qspi_host = profile->display_qspi_host;
    prepared.reset_gpio_number = profile->display_reset_gpio_number;
    prepared.backlight_gpio_number = profile->display_backlight_gpio_number;
    prepared.backlight_active_level = profile->display_backlight_active_level;
    prepared.backlight_gpio_configured = profile->display_backlight_gpio_number
        >= 0;
    prepared.color_inversion_enabled = profile->display_color_inversion_enabled;
    prepared.panel_width_pixels = profile->panel_width_pixels;
    prepared.panel_height_pixels = profile->panel_height_pixels;
    prepared.clock_half_period_microseconds = 1u;

    // Optional manual RGB settings and custom startup commands remain NULL.
    // The generated profile supplies everything required by SPI/QSPI boards.
    *configuration = prepared;

    return ESP_OK;
}

/// @brief Initialise a display directly from the generated YAML profile.
esp_err_t kct_display_controllers_initialize_from_build_profile(
    kct_display_controllers *display)
{
    if(display == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if(display->initialized || display->configuration_captured) {
        return ESP_ERR_INVALID_STATE;
    }

    kct_display_controllers_configuration configuration = {0};

    esp_err_t result =
        kct_display_controllers_get_build_configuration(&configuration);
    if(result != ESP_OK) {
        return result;
    }

    result = kct_display_controllers_initialize(display, &configuration);
    if(result == ESP_OK) {
        // Start with a black display before enabling the configured backlight.
        result = kct_display_controllers_fill_rectangle(
            display,
            0u,
            0u,
            display->active_width_pixels - 1u,
            display->active_height_pixels - 1u,
            0x0000u);
    }

    if(result == ESP_OK && configuration.backlight_gpio_configured) {
        result = kct_display_controllers_set_backlight(display, true);
    }

    if(result != ESP_OK) {
        esp_err_t cleanup_result =
            kct_display_controllers_deinitialize(display);
        return cleanup_result == ESP_OK ? result : cleanup_result;
    }

    return ESP_OK;
}

// End of file.
