///
/// @file test_guition_board_profile.c
///
/// @brief Check the generated Guition board identity and integrated profile
/// pair.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

// Check that the Guition board profile produces the intended typed GPIO
// mapping. Explicitly configured pins must remain distinguishable from
// unassigned ones.
// This checks the generated Guition board mappings and capability flags as
// published through typed accessors. Expectations represent the selected
// profile, not a probe of a physically connected board.

#include <assert.h>
#include <string.h>

#include "kct_device_configuration.h"

/// @brief Verify identity and known connections in the generated Guition
/// profile.
/// @details Match selected board pins and peripheral capability selections
/// against the generated profile.
static void test_guition_board_configuration(void)
{
    // Compare declared board pins against generated mappings
    // and detect incomplete or incompatible profiles.
    const kct_device_configuration_mcu_controller_boards_build_configuration
        *board =
        kct_device_configuration_get_mcu_controller_boards_build_profile();

    assert(board != NULL);
    assert(board->board_model ==
        KCT_MCU_CONTROLLER_BOARDS_MODEL_GUITION_JC4827W543C);
    assert(strcmp(board->device_id, "guition_jc4827w543c") == 0);
    assert(strcmp(board->manufacturer, "GUITION") == 0);
    assert(strcmp(board->device_model, "JC4827W543C") == 0);
    assert(strcmp(board->microcontroller_chip, "ESP32-S3") == 0);
    assert(strcmp(board->microcontroller_module, "ESP32-S3-WROOM-1-N4R8") == 0);

    // The shared GT911 I2C lines and microSD wiring are explicitly declared.
    assert(board->pin_mapping.i2c_data_gpio_number == 8);
    assert(board->pin_mapping.i2c_clock_gpio_number == 4);
    assert(board->pin_mapping.digital_gpio_numbers[0] == -1);
    assert(board->pin_mapping.spi_clock_gpio_number == 12);
    assert(board->pin_mapping.spi_controller_out_gpio_number == 11);
    assert(board->pin_mapping.spi_controller_in_gpio_number == 13);
    assert(board->minimum_flash_bytes == 4194304u);
    assert(board->minimum_accessible_psram_bytes == 6291456u);
    assert(board->esp_now_support ==
        KCT_MCU_CONTROLLER_BOARDS_ESP_NOW_SUPPORTED);
    assert(board->wifi_support ==
        KCT_MCU_CONTROLLER_BOARDS_WIRELESS_SUPPORTED);
    assert(board->bluetooth_classic_support ==
        KCT_MCU_CONTROLLER_BOARDS_WIRELESS_NOT_SUPPORTED);
    assert(board->bluetooth_ble_support ==
        KCT_MCU_CONTROLLER_BOARDS_WIRELESS_SUPPORTED);
    assert(board->pin_mapping.onboard_led_gpio_number == -1);
    assert(board->fixed_gpio_numbers[
        KCT_MCU_CONTROLLER_BOARDS_FIXED_GPIO_RGB_LED_DATA] == -1);
    assert(board->fixed_gpio_numbers[
        KCT_MCU_CONTROLLER_BOARDS_FIXED_GPIO_USB_DATA_PLUS] == 20);

    assert(kct_device_configuration_validate_mcu_board_profile(board,
        "ESP32-S3") ==
           KCT_DEVICE_CONFIGURATION_VALID);
    assert(kct_device_configuration_validate_profiles(
        kct_device_configuration_get_profiles(), "ESP32-S3") ==
           KCT_DEVICE_CONFIGURATION_VALID);

    // Invalid radio values and impossible Classic support are rejected.
    kct_device_configuration_mcu_controller_boards_build_configuration
        invalid_radio = *board;
    invalid_radio.bluetooth_classic_support =
        KCT_MCU_CONTROLLER_BOARDS_WIRELESS_SUPPORTED;
    assert(kct_device_configuration_validate_mcu_board_profile(
        &invalid_radio, "ESP32-S3") ==
        KCT_DEVICE_CONFIGURATION_PROFILE_CONFLICT);
    invalid_radio = *board;
    invalid_radio.wifi_support =
        (kct_mcu_controller_boards_wireless_support)255;
    assert(kct_device_configuration_validate_mcu_board_profile(
        &invalid_radio, "ESP32-S3") ==
        KCT_DEVICE_CONFIGURATION_PROFILE_CONFLICT);

    // GPIO45 belongs to the display; it cannot simultaneously be an LED.
    kct_device_configuration_mcu_controller_boards_build_configuration
        conflicting_board = *board;
    conflicting_board.pin_mapping.onboard_led_gpio_number = 45;
    kct_device_configuration_active_profiles conflicting_pair =
        *kct_device_configuration_get_profiles();
    conflicting_pair.mcu_board = &conflicting_board;
    assert(kct_device_configuration_validate_profiles(&conflicting_pair,
        "ESP32-S3") ==
           KCT_DEVICE_CONFIGURATION_CONFLICTING_GPIO);
}

/// @details Keep board-specific invariants separate from generic device profile
/// validation.
int main(void)
{
    test_guition_board_configuration();
    return 0;
}

// End of file.
