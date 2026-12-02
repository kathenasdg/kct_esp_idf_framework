///
/// @file kct_display_controllers_waveshare_4b.c
///
/// @brief Fixed RGB wiring and ST7701S panel sequence for Waveshare 4B.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <string.h>

#include "kct_display_controllers_waveshare_4b.h"
#include "kct_device_configuration_display_controllers.h"
#include "kct_io_expanders_tca9554.h"

/// @brief 480 by 480 RGB timings and MCU data wires from the Waveshare BSP.
/// @details ST7701S serial command wires belong to the TCA9554, not the MCU.
static const kct_display_controllers_rgb_configuration waveshare_rgb = {
    .pclk_gpio_number = 9,
    .hsync_gpio_number = 46,
    .vsync_gpio_number = 3,
    .de_gpio_number = 17,
    .data_gpio_numbers = {
        40, 41, 42, 2, 1, 21, 8, 18,
        45, 38, 39, 10, 11, 12, 13, 14
    },
    .pixel_clock_hertz = 16000000u,
    .hsync_pulse_width = 10u,
    .hsync_back_porch = 10u,
    .hsync_front_porch = 20u,
    .vsync_pulse_width = 10u,
    .vsync_back_porch = 10u,
    .vsync_front_porch = 10u,
    .framebuffer_in_psram = true
};

/// @brief Manufacturer-provided command sequence for this exact LCD panel.
/// @details Each optional payload has static lifetime. The display copies
/// no command data after initialization finishes.
static const kct_display_controllers_initialization_command
    waveshare_initialization_commands[] = {
    {.command = 0x11u, .data_bytes = NULL,
        .data_size = 0u, .delay_after_milliseconds = 120u},
    {.command = 0xFFu, .data_bytes = (const uint8_t[]){
        0x77u, 0x01u, 0x00u, 0x00u, 0x10u
    },
        .data_size = 5u, .delay_after_milliseconds = 0u},
    {.command = 0xC0u, .data_bytes = (const uint8_t[]){0x3Bu, 0x00u},
        .data_size = 2u, .delay_after_milliseconds = 0u},
    {.command = 0xC1u, .data_bytes = (const uint8_t[]){0x0Du, 0x02u},
        .data_size = 2u, .delay_after_milliseconds = 0u},
    {.command = 0xC2u, .data_bytes = (const uint8_t[]){0x21u, 0x08u},
        .data_size = 2u, .delay_after_milliseconds = 0u},
    {.command = 0xCDu, .data_bytes = (const uint8_t[]){0x08u},
        .data_size = 1u, .delay_after_milliseconds = 0u},
    {.command = 0xB0u, .data_bytes = (const uint8_t[]){
        0x00u, 0x11u, 0x18u, 0x0Eu, 0x11u, 0x06u, 0x07u,
        0x08u, 0x07u, 0x22u, 0x04u, 0x12u, 0x0Fu, 0xAAu,
        0x31u, 0x18u
    },
        .data_size = 16u, .delay_after_milliseconds = 0u},
    {.command = 0xB1u, .data_bytes = (const uint8_t[]){
        0x00u, 0x11u, 0x19u, 0x0Eu, 0x12u, 0x07u, 0x08u,
        0x08u, 0x08u, 0x22u, 0x04u, 0x11u, 0x11u, 0xA9u,
        0x32u, 0x18u
    },
        .data_size = 16u, .delay_after_milliseconds = 0u},
    {.command = 0xFFu, .data_bytes = (const uint8_t[]){
        0x77u, 0x01u, 0x00u, 0x00u, 0x11u
    },
        .data_size = 5u, .delay_after_milliseconds = 0u},
    {.command = 0xB0u, .data_bytes = (const uint8_t[]){0x60u},
        .data_size = 1u, .delay_after_milliseconds = 0u},
    {.command = 0xB1u, .data_bytes = (const uint8_t[]){0x30u},
        .data_size = 1u, .delay_after_milliseconds = 0u},
    {.command = 0xB2u, .data_bytes = (const uint8_t[]){0x87u},
        .data_size = 1u, .delay_after_milliseconds = 0u},
    {.command = 0xB3u, .data_bytes = (const uint8_t[]){0x80u},
        .data_size = 1u, .delay_after_milliseconds = 0u},
    {.command = 0xB5u, .data_bytes = (const uint8_t[]){0x49u},
        .data_size = 1u, .delay_after_milliseconds = 0u},
    {.command = 0xB7u, .data_bytes = (const uint8_t[]){0x85u},
        .data_size = 1u, .delay_after_milliseconds = 0u},
    {.command = 0xB8u, .data_bytes = (const uint8_t[]){0x21u},
        .data_size = 1u, .delay_after_milliseconds = 0u},
    {.command = 0xC1u, .data_bytes = (const uint8_t[]){0x78u},
        .data_size = 1u, .delay_after_milliseconds = 0u},
    {.command = 0xC2u, .data_bytes = (const uint8_t[]){0x78u},
        .data_size = 1u, .delay_after_milliseconds = 20u},
    {.command = 0xE0u, .data_bytes = (const uint8_t[]){0x00u, 0x1Bu, 0x02u},
        .data_size = 3u, .delay_after_milliseconds = 0u},
    {.command = 0xE1u, .data_bytes = (const uint8_t[]){
        0x08u, 0xA0u, 0x00u, 0x00u, 0x07u, 0xA0u, 0x00u,
        0x00u, 0x00u, 0x44u, 0x44u
    },
        .data_size = 11u, .delay_after_milliseconds = 0u},
    {.command = 0xE2u, .data_bytes = (const uint8_t[]){
        0x11u, 0x11u, 0x44u, 0x44u, 0xEDu, 0xA0u, 0x00u,
        0x00u, 0xECu, 0xA0u, 0x00u, 0x00u
    },
        .data_size = 12u, .delay_after_milliseconds = 0u},
    {.command = 0xE3u, .data_bytes = (const uint8_t[]){0x00u, 0x00u, 0x11u,
        0x11u},
        .data_size = 4u, .delay_after_milliseconds = 0u},
    {.command = 0xE4u, .data_bytes = (const uint8_t[]){0x44u, 0x44u},
        .data_size = 2u, .delay_after_milliseconds = 0u},
    {.command = 0xE5u, .data_bytes = (const uint8_t[]){
        0x0Au, 0xE9u, 0xD8u, 0xA0u, 0x0Cu, 0xEBu, 0xD8u,
        0xA0u, 0x0Eu, 0xEDu, 0xD8u, 0xA0u, 0x10u, 0xEFu,
        0xD8u, 0xA0u
    },
        .data_size = 16u, .delay_after_milliseconds = 0u},
    {.command = 0xE6u, .data_bytes = (const uint8_t[]){0x00u, 0x00u, 0x11u,
        0x11u},
        .data_size = 4u, .delay_after_milliseconds = 0u},
    {.command = 0xE7u, .data_bytes = (const uint8_t[]){0x44u, 0x44u},
        .data_size = 2u, .delay_after_milliseconds = 0u},
    {.command = 0xE8u, .data_bytes = (const uint8_t[]){
        0x09u, 0xE8u, 0xD8u, 0xA0u, 0x0Bu, 0xEAu, 0xD8u,
        0xA0u, 0x0Du, 0xECu, 0xD8u, 0xA0u, 0x0Fu, 0xEEu,
        0xD8u, 0xA0u
    },
        .data_size = 16u, .delay_after_milliseconds = 0u},
    {.command = 0xEBu, .data_bytes = (const uint8_t[]){
        0x02u, 0x00u, 0xE4u, 0xE4u, 0x88u, 0x00u, 0x40u
    },
        .data_size = 7u, .delay_after_milliseconds = 0u},
    {.command = 0xECu, .data_bytes = (const uint8_t[]){0x3Cu, 0x00u},
        .data_size = 2u, .delay_after_milliseconds = 0u},
    {.command = 0xEDu, .data_bytes = (const uint8_t[]){
        0xABu, 0x89u, 0x76u, 0x54u, 0x02u, 0xFFu, 0xFFu,
        0xFFu, 0xFFu, 0xFFu, 0xFFu, 0x20u, 0x45u, 0x67u,
        0x98u, 0xBAu
    },
        .data_size = 16u, .delay_after_milliseconds = 0u},
    {.command = 0xFFu, .data_bytes = (const uint8_t[]){
        0x77u, 0x01u, 0x00u, 0x00u, 0x00u
    },
        .data_size = 5u, .delay_after_milliseconds = 0u},
    {.command = 0x36u, .data_bytes = (const uint8_t[]){0x00u},
        .data_size = 1u, .delay_after_milliseconds = 0u},
    {.command = 0x3Au, .data_bytes = (const uint8_t[]){0x66u},
        .data_size = 1u, .delay_after_milliseconds = 0u},
    {.command = 0x21u, .data_bytes = NULL,
        .data_size = 0u, .delay_after_milliseconds = 120u},
    {.command = 0x29u, .data_bytes = NULL,
        .data_size = 0u, .delay_after_milliseconds = 0u},
};

/// @brief Prepare the exact board configuration using the shared expander.
/// @details The borrowed expander and I2C bus must remain alive until display
/// deinitialization. This function performs no hardware operations.
esp_err_t kct_display_controllers_waveshare_4b_get_configuration(
    kct_display_controllers_configuration *configuration,
    kct_io_expanders_tca9554 *expander)
{
    if(configuration == NULL || expander == NULL || !expander->initialized) {
        return ESP_ERR_INVALID_ARG;
    }

    const kct_device_configuration_profile *profile =
        kct_device_configuration_get_display_controller_boards_build_profile();
    if(profile == NULL || profile->device_model !=
        KCT_DEVICE_CONFIGURATION_MODEL_WAVESHARE_ESP32_S3_TOUCH_LCD_4B ||
        strcmp(profile->device_id,
            "waveshare_esp32_s3_touch_lcd_4b") != 0 ||
        strcmp(profile->display_controller_name, "ST7701S") != 0 ||
        strcmp(profile->display_interface, "RGB") != 0 ||
        profile->panel_width_pixels != 480u ||
        profile->panel_height_pixels != 480u ||
        profile->display_chip_select_gpio_number != 0 ||
        profile->display_clock_gpio_number != 2 ||
        profile->display_data_out_gpio_number != 1 ||
        profile->display_backlight_gpio_number != 4 ||
        !profile->display_driver_supported) {
        return ESP_ERR_NOT_SUPPORTED;
    }

    // Serial startup uses TCA9554 EXIO0/2/1, never MCU GPIO0/2/1.
    const kct_display_controllers_configuration prepared = {
        .controller = KCT_DISPLAY_CONTROLLERS_CONTROLLER_ST7701S,
        .bus = KCT_DISPLAY_CONTROLLERS_BUS_RGB,
        .chip_select_gpio_number = 0,
        .clock_gpio_number = 2,
        .data_gpio_number = 1,
        .data_command_gpio_number = GPIO_NUM_NC,
        .reset_gpio_number = GPIO_NUM_NC,
        .backlight_gpio_number = 4,
        .backlight_active_level = 0u,
        .backlight_gpio_configured = true,
        .qspi_data1_gpio_number = GPIO_NUM_NC,
        .qspi_data2_gpio_number = GPIO_NUM_NC,
        .qspi_data3_gpio_number = GPIO_NUM_NC,
        .rotation = KCT_DISPLAY_CONTROLLERS_ROTATION_ZERO,
        .rgb = &waveshare_rgb,
        .serial_control_expander = expander,
        .initialization_commands = waveshare_initialization_commands,
        .initialization_command_count =
            sizeof(waveshare_initialization_commands) /
            sizeof(waveshare_initialization_commands[0]),
        .panel_width_pixels = 480u,
        .panel_height_pixels = 480u,
        .st7701s_spi_falling_edge = false,
        .clock_half_period_microseconds = 1u,
        .color_inversion_enabled = false
    };

    *configuration = prepared;

    return ESP_OK;
}

/// @brief Initialise the selected Waveshare board panel from fixed wiring.
esp_err_t kct_display_controllers_waveshare_4b_initialize(
    kct_display_controllers *display,
    kct_io_expanders_tca9554 *expander)
{
    if(display == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if(display->initialized || display->configuration_captured) {
        return ESP_ERR_INVALID_STATE;
    }

    kct_display_controllers_configuration configuration = {0};
    esp_err_t result =
        kct_display_controllers_waveshare_4b_get_configuration(
            &configuration, expander);
    if(result != ESP_OK) {
        return result;
    }

    result = kct_display_controllers_initialize(display, &configuration);
    if(result == ESP_OK) {
        // Clear the complete scanout buffer before illuminating the panel.
        result = kct_display_controllers_fill_rectangle(display, 0u, 0u,
            configuration.panel_width_pixels - 1u,
            configuration.panel_height_pixels - 1u, 0x0000u);
    }

    if(result == ESP_OK) {
        result = kct_display_controllers_set_backlight(display, true);
    }

    if(result != ESP_OK && display->configuration_captured) {
        const esp_err_t cleanup_result =
            kct_display_controllers_deinitialize(display);
        if(cleanup_result != ESP_OK) {
            return cleanup_result;
        }
    }

    return result;
}

// End of file.
