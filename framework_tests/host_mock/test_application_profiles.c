///
/// @file test_application_profiles.c
///
/// @brief Check that the application-level display API honours the selected
/// YAML.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

// Inject an editable generated display profile and record every display API
// call. Assertions cover default mapping, ownership, safe failure and retry
// behaviour.
// Boundary under test: the real application profile adapter builds a public
// display configuration; the mock display implementation records calls only.
// Test failures should expose unsafe partial startup or profile interpretation.

#include <assert.h>
#include <stdbool.h>
#include <string.h>

#include "kct_display_controllers.h"
#include "kct_device_configuration_display_controllers.h"

static kct_device_configuration_profile selected_profile;
// API counters distinguish successful startup from duplicate attempts.
static int initialization_calls;
static int clear_calls;
static int backlight_calls;
static int deinitialization_calls;
static esp_err_t fill_result = ESP_OK;

/// @details Return the mutable fixture directly so each changed YAML-derived
/// field reaches the real adapter.
const kct_device_configuration_profile *
kct_device_configuration_get_display_controller_boards_build_profile(void)
{
    return &selected_profile;
}

/// @details Capture the translated configuration and mark the instance live; no
/// hardware is allocated here.
esp_err_t kct_display_controllers_initialize(
    kct_display_controllers *display,
    const kct_display_controllers_configuration *configuration)
{
    initialization_calls++;
    display->configuration = *configuration;
    display->initialized = true;
    display->active_width_pixels = configuration->panel_width_pixels;
    display->active_height_pixels = configuration->panel_height_pixels;
    return ESP_OK;
}

/// @details Enforce an entire 480 by 272 black clear before backlight enable.
/// The fault switch simulates an unsuccessful clear.
esp_err_t kct_display_controllers_fill_rectangle(
    kct_display_controllers *display,
    uint16_t x_start,
    uint16_t y_start,
    uint16_t x_end,
    uint16_t y_end,
    uint16_t colour)
{
    assert(display->initialized);
    assert(x_start == 0u && y_start == 0u);
    assert(x_end == 479u && y_end == 271u);
    assert(colour == 0u);
    clear_calls++;
    return fill_result;
}

/// @details Accept enabling the lamp only after display initialization; the
/// call counter detects premature activation.
esp_err_t kct_display_controllers_set_backlight(
    kct_display_controllers *display,
    bool enabled)
{
    assert(display->initialized);
    assert(enabled);
    backlight_calls++;
    return ESP_OK;
}

/// @details Clear the live flag and count rollback after an unsuccessful first
/// frame.
esp_err_t kct_display_controllers_deinitialize(kct_display_controllers *display)
{
    deinitialization_calls++;
    display->initialized = false;
    return ESP_OK;
}

/// @details Start from a zeroed board profile and supply distinct QSPI pin
/// assignments and 480 by 272 geometry.
static void configure_guition(void)
{
    memset(&selected_profile, 0, sizeof(selected_profile));
    selected_profile.display_controller_name = "NV3041A";
    selected_profile.display_interface = "QSPI";
    selected_profile.display_driver_supported = true;
    selected_profile.display_gpio_mapping_complete = true;
    selected_profile.panel_width_pixels = 480u;
    selected_profile.panel_height_pixels = 272u;
    selected_profile.default_rotation = 0u;
    selected_profile.display_chip_select_gpio_number = 45;
    selected_profile.display_clock_gpio_number = 47;
    selected_profile.display_data_out_gpio_number = 21;
    selected_profile.display_data_in_gpio_number = 48;
    selected_profile.display_qspi_data2_gpio_number = 40;
    selected_profile.display_qspi_data3_gpio_number = 39;
    selected_profile.display_qspi_clock_frequency_hertz = 20000000u;
    selected_profile.display_reset_gpio_number = GPIO_NUM_NC;
    selected_profile.display_backlight_gpio_number = 1;
    selected_profile.display_backlight_active_level = 1u;
    selected_profile.display_color_inversion_enabled = true;
}

/// @details Retest the same adapter under unsupported drivers, invalid
/// rotation, invalid QSPI wiring and the SPI versus SPI4 selection.
int main(void)
{
    // First verify that the YAML-derived bus pins map into the public API;
    // then check repeated initialisation, drawing failure and cleanup.
    configure_guition();

    kct_display_controllers_configuration config = {0};
    assert(kct_display_controllers_get_build_configuration(&config) == ESP_OK);
    assert(config.controller == KCT_DISPLAY_CONTROLLERS_CONTROLLER_NV3041A);
    assert(config.bus == KCT_DISPLAY_CONTROLLERS_BUS_QSPI);
    assert(config.chip_select_gpio_number == 45);
    assert(config.qspi_data1_gpio_number == 48);
    assert(config.qspi_data2_gpio_number == 40);
    assert(config.qspi_data3_gpio_number == 39);
    assert(config.backlight_gpio_configured);
    assert(config.color_inversion_enabled);
    assert(config.rgb == NULL);

    kct_display_controllers display = {0};
    assert(kct_display_controllers_initialize_from_build_profile(&display) ==
        ESP_OK);
    assert(initialization_calls == 1);
    assert(clear_calls == 1);
    assert(backlight_calls == 1);
    assert(display.initialized);

    // This also checks that a duplicate request does not claim new resources.
    // A second initialisation must leave the working instance untouched.
    assert(kct_display_controllers_initialize_from_build_profile(&display) ==
        ESP_ERR_INVALID_STATE);
    assert(initialization_calls == 1);
    assert(deinitialization_calls == 0);

    assert(kct_display_controllers_deinitialize(&display) == ESP_OK);

    // Clear failure must undo the driver setup and avoid lighting the
    // backlight.
    fill_result = ESP_FAIL;
    assert(kct_display_controllers_initialize_from_build_profile(&display) ==
        ESP_FAIL);
    assert(deinitialization_calls == 2);
    assert(backlight_calls == 1);
    fill_result = ESP_OK;

    selected_profile.display_driver_supported = false;
    assert(kct_display_controllers_get_build_configuration(&config) ==
        ESP_ERR_NOT_SUPPORTED);
    selected_profile.display_driver_supported = true;

    selected_profile.default_rotation = 45u;
    assert(kct_display_controllers_get_build_configuration(&config) ==
        ESP_ERR_INVALID_ARG);
    selected_profile.default_rotation = 0u;

    // Hardware four-pin SPI is selected explicitly; ordinary SPI remains
    // the existing software-driven option for older profiles.
    selected_profile.display_controller_name = "ST7796S";
    selected_profile.display_interface = "SPI4";
    selected_profile.display_data_command_gpio_number = 5;
    selected_profile.display_qspi_clock_frequency_hertz = 12000000u;
    assert(kct_display_controllers_get_build_configuration(&config) == ESP_OK);
    assert(config.bus == KCT_DISPLAY_CONTROLLERS_BUS_HARDWARE_SPI);
    selected_profile.display_interface = "SPI";
    assert(kct_display_controllers_get_build_configuration(&config) == ESP_OK);
    assert(config.bus == KCT_DISPLAY_CONTROLLERS_BUS_SOFTWARE_SPI);
    selected_profile.display_interface = "SPI4";
    selected_profile.display_qspi_clock_frequency_hertz = 0u;
    assert(kct_display_controllers_get_build_configuration(&config) ==
        ESP_ERR_NOT_SUPPORTED);
    selected_profile.display_controller_name = "NV3041A";
    selected_profile.display_qspi_clock_frequency_hertz = 20000000u;
    selected_profile.display_interface = "RGB";
    assert(kct_display_controllers_get_build_configuration(&config) ==
        ESP_ERR_NOT_SUPPORTED);
    selected_profile.display_interface = "QSPI";

    selected_profile.display_qspi_data3_gpio_number = GPIO_NUM_NC;
    assert(kct_display_controllers_get_build_configuration(&config) ==
        ESP_ERR_NOT_SUPPORTED);

    return 0;
}

// End of file.
