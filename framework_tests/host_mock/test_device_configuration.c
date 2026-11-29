///
/// @file test_device_configuration.c
///
/// @brief Exercise the shared typed build-profile and validation interfaces.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

// Compare generated identities, supported interfaces and pin-validation
// outcomes. A driver existing in C does not imply its hardware YAML is ready.
// This uses the framework configuration and validation code rather than
// reimplementing its policies. Assertions distinguish hardware support, valid
// generated values and whether a complete device can be initialised.

#include <assert.h>
#include <string.h>

#include "kct_device_configuration.h"

/// @brief Test identity views without altering existing generated profile
/// members.
/// @details All typed views must refer to the generated profile storage, never
/// copies with changed ownership.
static void test_shared_accessors(void)
{
    // Confirm that typed views borrow the same generated objects
    // and do not silently manufacture a ready MCU profile.
    const kct_device_configuration_active_profiles *profiles =
        kct_device_configuration_get_profiles();
    assert(profiles != NULL);
    assert(profiles->display ==
        kct_device_configuration_get_display_controller_boards_build_profile());
    assert(profiles->mcu_board ==
        kct_device_configuration_get_mcu_controller_boards_build_profile());
    assert(profiles->mcu_board->esp_now_support ==
        KCT_MCU_CONTROLLER_BOARDS_ESP_NOW_AUTO);
    assert(profiles->mcu_board->wifi_support ==
        KCT_MCU_CONTROLLER_BOARDS_WIRELESS_AUTO);
    assert(profiles->mcu_board->bluetooth_classic_support ==
        KCT_MCU_CONTROLLER_BOARDS_WIRELESS_AUTO);
    assert(profiles->mcu_board->bluetooth_ble_support ==
        KCT_MCU_CONTROLLER_BOARDS_WIRELESS_AUTO);
    assert(profiles->mcu_board->sd_card_spi_host ==
        KCT_MCU_CONTROLLER_BOARDS_SD_CARD_SPI_HOST_NONE);

    // Identity views must point to the chosen display and board, not defaults.
    const kct_device_configuration_identity display_identity =
        kct_device_configuration_get_display_identity();
    const kct_device_configuration_identity board_identity =
        kct_device_configuration_get_mcu_board_identity();
    assert(strcmp(display_identity.device_id, "guition_jc4827w543c") == 0);
    assert(strcmp(board_identity.device_id, "generic") == 0);
    assert(strcmp(display_identity.model_name, profiles->display->model_name)
        == 0);
    assert(strcmp(board_identity.model_name, profiles->mcu_board->device_model)
        == 0);

    // The real Guition display is ready, but the generic MCU pinout is not.
    assert(kct_device_configuration_validate_display_profile(profiles->display,
        "ESP32-S3") ==
           KCT_DEVICE_CONFIGURATION_VALID);
    assert(kct_device_configuration_validate_mcu_board_profile(
        profiles->mcu_board, "ESP32-S3") ==
           KCT_DEVICE_CONFIGURATION_INCOMPLETE);
    assert(kct_device_configuration_validate_profiles(profiles, "ESP32-S3") ==
           KCT_DEVICE_CONFIGURATION_INCOMPLETE);
    assert(kct_device_configuration_validate_display_profile(profiles->display,
        "ESP32-P4") ==
           KCT_DEVICE_CONFIGURATION_INCOMPATIBLE_CHIP);
}

/// @brief Test the distinction between implemented drivers and ready YAML
/// profiles.
/// @details Distinguish an implemented C driver from incomplete wiring or an
/// unsupported interface in YAML.
static void test_capabilities(void)
{
    // Separate native driver support, YAML interface support
    // and readiness to initialise a real device.
    // Controller recognition does not imply usable YAML or physical wiring.
    const char *const names[] = {
        "NV3041A", "ILI6485", "ST7701S", "ST7796S", "ST7262", "CO5300"
    };
    for(size_t index = 0u; index < sizeof(names) / sizeof(names[0]); index++) {
        assert(kct_device_configuration_find_display_capability(names[index])
            != NULL);
    }
    assert(kct_device_configuration_find_display_capability("not-a-controller")
        == NULL);
    assert(kct_device_configuration_display_supports_interface("ST7701S",
        "RGB"));
    assert(!kct_device_configuration_display_yaml_supports_interface("ST7701S",
        "RGB"));
    assert(kct_device_configuration_display_supports_interface("ST7262",
        "RGB"));
    assert(kct_device_configuration_display_yaml_supports_interface("NV3041A",
        "QSPI"));
    assert(kct_device_configuration_display_yaml_supports_interface("NV3041A",
        "SPI"));
    assert(kct_device_configuration_display_yaml_supports_interface("ST7796S",
        "SPI"));
    assert(kct_device_configuration_display_yaml_supports_interface("ST7796S",
        "SPI4"));
    assert(kct_device_configuration_display_profile_is_ready("ST7796S",
        "SPI4"));
    assert(!kct_device_configuration_display_supports_interface("NV3041A",
        "SPI4"));
    assert(!kct_device_configuration_display_yaml_supports_interface(
        "ILI6485", "SPI4"));
    assert(kct_device_configuration_display_yaml_supports_interface("CO5300",
        "QSPI"));
    assert(!kct_device_configuration_display_profile_is_ready("CO5300",
        "QSPI"));
    assert(!kct_device_configuration_display_profile_is_ready("ILI6485",
        "SPI"));
    assert(kct_device_configuration_display_profile_is_ready("NV3041A",
        "QSPI"));
    assert(kct_device_configuration_display_profile_is_ready("ST7796S", "SPI"));
    assert(!kct_device_configuration_display_supports_interface("CO5300",
        "SPI"));
    assert(kct_device_configuration_interface_bit("invalid") == 0u);

    const kct_device_configuration_touch_capability *cst =
        kct_device_configuration_find_touch_capability("CST9220");
    assert(cst != NULL && cst->fixed_i2c_address == 0x5A);

    // The capability table can also describe a controller without a fixed
    // address.
    const kct_device_configuration_touch_capability *generic =
        kct_device_configuration_find_touch_capability("GENERIC");
    assert(generic != NULL && generic->fixed_i2c_address == -1);

    // Validate the complete seven-bit range before any value is narrowed.
    assert(kct_device_configuration_touch_address_is_valid("GENERIC", 0));
    assert(kct_device_configuration_touch_address_is_valid("GENERIC", 127));
    assert(!kct_device_configuration_touch_address_is_valid("GENERIC", -1));
    assert(!kct_device_configuration_touch_address_is_valid("GENERIC", 128));
    assert(!kct_device_configuration_touch_address_is_valid("GENERIC", 256));
    assert(kct_device_configuration_touch_address_is_valid("GT911", 0x5D));
    assert(kct_device_configuration_touch_address_is_valid("GT911", 0x14));
    assert(!kct_device_configuration_touch_address_is_valid("GT911", 0x38));
    assert(kct_device_configuration_touch_address_is_valid("FT6336U", 0x38));
    assert(!kct_device_configuration_touch_address_is_valid("FT6336U", 0x5D));
    assert(kct_device_configuration_touch_selection_matches("automatic",
        "GT911"));
    assert(!kct_device_configuration_touch_selection_matches("automatic",
        "GENERIC"));
    assert(!kct_device_configuration_touch_selection_matches("automatic",
        "CST816S"));
    assert(kct_device_configuration_touch_selection_matches("ft6336u",
        "FT6336U"));
    assert(!kct_device_configuration_touch_selection_matches("gt911",
        "FT6336U"));
}

/// @brief Detect invalid display wiring, touch addresses, and incomplete
/// profiles.
/// @details Reject invalid combinations before allocating display driver
/// resources.
static void test_display_validation(void)
{
    // Validate geometry, interfaces and model compatibility before
    // any display controller claims a bus or pin.
    const kct_device_configuration_profile *original =
        kct_device_configuration_get_profiles()->display;
    kct_device_configuration_profile copy = *original;

    copy.display_clock_gpio_number = copy.display_chip_select_gpio_number;
    assert(kct_device_configuration_validate_display_profile(&copy, NULL) ==
           KCT_DEVICE_CONFIGURATION_CONFLICTING_GPIO);
    copy = *original;
    copy.display_clock_gpio_number = 99;
    assert(kct_device_configuration_validate_display_profile(&copy, NULL) ==
           KCT_DEVICE_CONFIGURATION_INVALID_GPIO);
    copy = *original;
    copy.touch_i2c_address = -1;
    assert(kct_device_configuration_validate_display_profile(&copy, NULL) ==
           KCT_DEVICE_CONFIGURATION_INCOMPLETE);
    copy = *original;
    copy.touch_i2c_address = 0x38;
    assert(kct_device_configuration_validate_display_profile(&copy, NULL) ==
           KCT_DEVICE_CONFIGURATION_INCOMPLETE);
    copy = *original;
    copy.touch_selection = KCT_DEVICE_CONFIGURATION_TOUCH_SELECTION_CST9220;
    assert(kct_device_configuration_validate_display_profile(&copy, NULL) ==
           KCT_DEVICE_CONFIGURATION_UNSUPPORTED_CONTROLLER);
    copy = *original;
    copy.display_gpio_mapping_complete = false;
    assert(kct_device_configuration_validate_display_profile(&copy, NULL) ==
           KCT_DEVICE_CONFIGURATION_INCOMPLETE);
    copy = *original;
    copy.display_controller_name = "ST7262";
    assert(kct_device_configuration_validate_display_profile(&copy, NULL) ==
           KCT_DEVICE_CONFIGURATION_UNSUPPORTED_INTERFACE);
    copy = *original;
    copy.display_controller_name = "UNKNOWN_CHIP";
    assert(kct_device_configuration_validate_display_profile(&copy, NULL) ==
           KCT_DEVICE_CONFIGURATION_UNSUPPORTED_CONTROLLER);
    assert(kct_device_configuration_validate_display_profile(NULL, NULL) ==
           KCT_DEVICE_CONFIGURATION_INVALID_ARGUMENT);
}

/// @brief Verify chip matching, reserved pins, and multi-profile consistency.
/// @details Check consistency across board and display identities, peripheral
/// reservations and runtime readiness.
static void test_mcu_and_combined_validation(void)
{
    // Combined checks must preserve the least-ready member
    // and identify incompatible chips explicitly.
    const kct_device_configuration_active_profiles *original =
        kct_device_configuration_get_profiles();
    kct_device_configuration_profile display = *original->display;
    kct_device_configuration_mcu_controller_boards_build_configuration board =
        *original->mcu_board;
    board.board_model = KCT_MCU_CONTROLLER_BOARDS_MODEL_ESPDUINO_S3;
    board.device_id = "espduino_s3";
    board.microcontroller_chip = "ESP32-S3";
    assert(kct_device_configuration_validate_mcu_board_profile(&board,
        "ESP32-S3") ==
           KCT_DEVICE_CONFIGURATION_VALID);
    assert(kct_device_configuration_validate_mcu_board_profile(&board,
        "ESP32-P4") ==
           KCT_DEVICE_CONFIGURATION_INCOMPATIBLE_CHIP);
    board.device_id = "wrong_board";
    assert(kct_device_configuration_validate_mcu_board_profile(&board, NULL) ==
           KCT_DEVICE_CONFIGURATION_PROFILE_CONFLICT);
    board.device_id = "espduino_s3";
    // An SD host must be recognised and must agree with all four SD pins.
    board.sd_card_spi_host = (kct_mcu_controller_boards_sd_card_spi_host)99;
    assert(kct_device_configuration_validate_mcu_board_profile(
        &board, NULL) == KCT_DEVICE_CONFIGURATION_PROFILE_CONFLICT);
    board.sd_card_spi_host =
        KCT_MCU_CONTROLLER_BOARDS_SD_CARD_SPI_HOST_SPI3;
    assert(kct_device_configuration_validate_mcu_board_profile(
        &board, NULL) == KCT_DEVICE_CONFIGURATION_INCOMPLETE);
    board.sd_card_spi_host =
        KCT_MCU_CONTROLLER_BOARDS_SD_CARD_SPI_HOST_NONE;
    board.fixed_gpio_numbers[
        KCT_MCU_CONTROLLER_BOARDS_FIXED_GPIO_SD_CARD_CHIP_SELECT] = 10;
    assert(kct_device_configuration_validate_mcu_board_profile(
        &board, NULL) == KCT_DEVICE_CONFIGURATION_INCOMPLETE);
    board.fixed_gpio_numbers[
        KCT_MCU_CONTROLLER_BOARDS_FIXED_GPIO_SD_CARD_CHIP_SELECT] = -1;
    board.pin_mapping.digital_gpio_numbers[0] = 23;
    assert(kct_device_configuration_validate_mcu_board_profile(&board, NULL) ==
           KCT_DEVICE_CONFIGURATION_INVALID_GPIO);
    board.pin_mapping.digital_gpio_numbers[0] = -1;

    // A matching integrated Guition profile is permitted; a mismatched
    // identifier must be rejected even with the correct board enum.
    board.board_model = KCT_MCU_CONTROLLER_BOARDS_MODEL_GUITION_JC4827W543C;
    board.device_id = "guition_jc4827w543c";
    assert(kct_device_configuration_validate_mcu_board_profile(&board,
        "ESP32-S3") ==
           KCT_DEVICE_CONFIGURATION_VALID);
    board.device_id = "keyestudio_esp32_s3_pro";
    assert(kct_device_configuration_validate_mcu_board_profile(&board,
        "ESP32-S3") ==
           KCT_DEVICE_CONFIGURATION_PROFILE_CONFLICT);
    board.board_model = KCT_MCU_CONTROLLER_BOARDS_MODEL_ESPDUINO_S3;
    board.device_id = "espduino_s3";

    kct_device_configuration_active_profiles selected = {
        .display = &display,
        .mcu_board = &board
    };
    assert(kct_device_configuration_validate_profiles(&selected, "ESP32-S3") ==
           KCT_DEVICE_CONFIGURATION_PROFILE_CONFLICT);
    board.board_model = KCT_MCU_CONTROLLER_BOARDS_MODEL_GUITION_JC4827W543C;
    board.device_id = "guition_jc4827w543c";
    assert(kct_device_configuration_validate_profiles(&selected, "ESP32-S3") ==
           KCT_DEVICE_CONFIGURATION_VALID);
    board.board_model = KCT_MCU_CONTROLLER_BOARDS_MODEL_ESPDUINO_S3;
    board.device_id = "espduino_s3";
    display.integrated_main_controller = false;
    assert(kct_device_configuration_validate_profiles(&selected, "ESP32-S3") ==
           KCT_DEVICE_CONFIGURATION_VALID);
    board.fixed_gpio_numbers[0] = display.display_chip_select_gpio_number;
    assert(kct_device_configuration_validate_profiles(&selected, "ESP32-S3") ==
           KCT_DEVICE_CONFIGURATION_CONFLICTING_GPIO);
    assert(kct_device_configuration_validate_profiles(NULL, NULL) ==
           KCT_DEVICE_CONFIGURATION_INVALID_ARGUMENT);
    assert(strcmp(kct_device_configuration_validation_message(
        KCT_DEVICE_CONFIGURATION_CONFLICTING_GPIO),
        "GPIO assignment conflicts with another connection") == 0);
}

/// @brief Check shared I2C and detect a real SD/display pin clash.
/// @details An allowed shared bus is different from two drivers claiming one
/// exclusive GPIO.
static void test_peripheral_gpio_claims(void)
{
    // Conflicting pin claims must fail even when independent
    // individual peripheral configurations appear valid.
    kct_device_configuration_pin_claim claims[] = {
        {8, KCT_DEVICE_CONFIGURATION_PIN_I2C_DATA, "Touch"},
        {8, KCT_DEVICE_CONFIGURATION_PIN_I2C_DATA, "Other I2C"},
        {10, KCT_DEVICE_CONFIGURATION_PIN_EXCLUSIVE, "SD card"},
        {10, KCT_DEVICE_CONFIGURATION_PIN_EXCLUSIVE, "Display"}
    };
    kct_device_configuration_pin_conflict problem = {0};
    assert(kct_device_configuration_check_gpio_claims(claims, 2u,
        &problem) == KCT_DEVICE_CONFIGURATION_VALID);
    assert(kct_device_configuration_check_gpio_claims(claims, 4u,
        &problem) == KCT_DEVICE_CONFIGURATION_CONFLICTING_GPIO);
    assert(problem.gpio == 10 &&
        strcmp(problem.first_owner, "SD card") == 0 &&
        strcmp(problem.second_owner, "Display") == 0);

    const kct_device_configuration_active_profiles *original =
        kct_device_configuration_get_profiles();
    kct_device_configuration_profile display = *original->display;
    kct_device_configuration_mcu_controller_boards_build_configuration board =
        *original->mcu_board;
    board.fixed_gpio_numbers[
        KCT_MCU_CONTROLLER_BOARDS_FIXED_GPIO_SD_CARD_CHIP_SELECT] = 10;
    board.fixed_gpio_numbers[
        KCT_MCU_CONTROLLER_BOARDS_FIXED_GPIO_SD_CARD_COMMAND] = 11;
    board.fixed_gpio_numbers[
        KCT_MCU_CONTROLLER_BOARDS_FIXED_GPIO_SD_CARD_CLOCK] = 12;
    board.fixed_gpio_numbers[
        KCT_MCU_CONTROLLER_BOARDS_FIXED_GPIO_SD_CARD_DATA_ZERO] = 13;
    kct_device_configuration_active_profiles active = {&display, &board};
    assert(kct_device_configuration_check_active_peripherals(&active,
        true, false, false, &problem) == KCT_DEVICE_CONFIGURATION_VALID);
    display.touch_interrupt_gpio_number = 10;
    assert(kct_device_configuration_check_active_peripherals(&active,
        true, false, false, &problem) ==
        KCT_DEVICE_CONFIGURATION_CONFLICTING_GPIO);
    assert(problem.gpio == 10);

    // Disabled audio must not claim I2S pins. When enabled, collisions
    // with the display must be rejected by the same pin checker.
    display.touch_interrupt_gpio_number =
        original->display->touch_interrupt_gpio_number;
    assert(kct_device_configuration_check_active_peripherals(&active,
        false, false, true, &problem) == KCT_DEVICE_CONFIGURATION_VALID);
    display.audio.bit_clock_gpio_number =
        display.display_chip_select_gpio_number;
    assert(kct_device_configuration_check_active_peripherals(&active,
        false, false, false, &problem) == KCT_DEVICE_CONFIGURATION_VALID);
    assert(kct_device_configuration_check_active_peripherals(&active,
        false, false, true, &problem) ==
        KCT_DEVICE_CONFIGURATION_CONFLICTING_GPIO);
    assert(problem.gpio == display.display_chip_select_gpio_number);
}

/// @details Run pin ownership checks alongside the individual and aggregate
/// profile validations.
int main(void)
{
    test_peripheral_gpio_claims();
    test_shared_accessors();
    test_capabilities();
    test_display_validation();
    test_mcu_and_combined_validation();
    return 0;
}

// End of file.
