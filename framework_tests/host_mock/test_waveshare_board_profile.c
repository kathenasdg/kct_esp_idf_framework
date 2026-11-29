///
/// @file test_waveshare_board_profile.c
///
/// @brief Validate the generated Waveshare 4B identity and shared pins.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <assert.h>
#include <string.h>

#include "kct_device_configuration.h"

/// @brief Check the exact display, GT911, speaker, and MCU profile pair.
static void test_waveshare_board_configuration(void)
{
    const kct_device_configuration_active_profiles *profiles =
        kct_device_configuration_get_profiles();
    assert(profiles != NULL && profiles->display != NULL &&
        profiles->mcu_board != NULL);
    const kct_device_configuration_profile *display = profiles->display;
    const kct_device_configuration_mcu_controller_boards_build_configuration
        *board = profiles->mcu_board;

    assert(display->device_model ==
        KCT_DEVICE_CONFIGURATION_MODEL_WAVESHARE_ESP32_S3_TOUCH_LCD_4B);
    assert(board->board_model ==
        KCT_MCU_CONTROLLER_BOARDS_MODEL_WAVESHARE_ESP32_S3_TOUCH_LCD_4B);
    assert(strcmp(display->display_controller_name, "ST7701S") == 0);
    assert(strcmp(display->display_interface, "RGB") == 0);
    assert(display->display_driver_supported);
    assert(display->panel_width_pixels == 480u);
    assert(display->panel_height_pixels == 480u);
    // These are expander pins; they must not be validated as ESP GPIOs.
    assert(display->display_chip_select_gpio_number == 0);
    assert(display->display_clock_gpio_number == 2);
    assert(display->display_data_out_gpio_number == 1);
    assert(display->touch_i2c_address == 0x14u);
    assert(display->touch_i2c_data_gpio_number == 47);
    assert(display->touch_i2c_clock_gpio_number == 48);
    assert(display->display_backlight_gpio_number == 4);
    assert(strcmp(display->audio.codec_name, "ES8311") == 0);
    assert(display->audio.output_enabled && !display->audio.input_enabled);
    assert(display->audio.master_clock_gpio_number == 5);
    assert(display->audio.bit_clock_gpio_number == 16);
    assert(display->audio.word_select_gpio_number == 7);
    assert(display->audio.data_out_gpio_number == 6);
    assert(display->audio.amplifier_enable_gpio_number == -1);
    assert(board->minimum_flash_bytes == 16777216u);
    assert(board->minimum_accessible_psram_bytes == 6291456u);
    assert(kct_device_configuration_validate_profiles(profiles,
        "ESP32-S3") == KCT_DEVICE_CONFIGURATION_VALID);

    // Incorrect expander wiring and mismatched selected MCU must fail.
    kct_device_configuration_profile invalid_display = *display;
    invalid_display.display_clock_gpio_number = 4;
    assert(kct_device_configuration_validate_display_profile(
        &invalid_display, "ESP32-S3") ==
        KCT_DEVICE_CONFIGURATION_PROFILE_CONFLICT);
    invalid_display = *display;
    invalid_display.touch_i2c_address = 0x5Du;
    assert(kct_device_configuration_validate_display_profile(
        &invalid_display, "ESP32-S3") ==
        KCT_DEVICE_CONFIGURATION_PROFILE_CONFLICT);
    invalid_display = *display;
    invalid_display.audio.data_out_gpio_number = 15;
    assert(kct_device_configuration_validate_display_profile(
        &invalid_display, "ESP32-S3") ==
        KCT_DEVICE_CONFIGURATION_PROFILE_CONFLICT);
    invalid_display = *display;
    invalid_display.touch_i2c_clock_gpio_number = 47;
    assert(kct_device_configuration_validate_display_profile(
        &invalid_display, "ESP32-S3") ==
        KCT_DEVICE_CONFIGURATION_PROFILE_CONFLICT);
    kct_device_configuration_active_profiles invalid_pair = *profiles;
    kct_device_configuration_mcu_controller_boards_build_configuration
        invalid_board = *board;
    invalid_board.board_model = KCT_MCU_CONTROLLER_BOARDS_MODEL_ESPDUINO_S3;
    invalid_pair.mcu_board = &invalid_board;
    assert(kct_device_configuration_validate_profiles(
        &invalid_pair, "ESP32-S3") !=
        KCT_DEVICE_CONFIGURATION_VALID);
}

/// @brief Run the board's generated-profile and rejection checks.
int main(void)
{
    test_waveshare_board_configuration();
    return 0;
}

// End of file.
