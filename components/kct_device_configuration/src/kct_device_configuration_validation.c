///
/// @file kct_device_configuration_validation.c
///
/// @brief Validate typed profiles, chip identity and known GPIO conflicts.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <stddef.h>
#include <string.h>

#include "kct_device_configuration.h"
#include "kct_device_configuration_gpio.h"

/// @brief Add a configured pin to the list of occupied connections.
/// @details Ignore unassigned pins, reject repeat assignments and guard the
/// caller-provided fixed buffer capacity.
/// @param number GPIO number to add.
/// @param pins Array holding previous assignments.
/// @param count Current array length, updated on success.
/// @param capacity Maximum number of entries.
/// @return true if the pin is unassigned or successfully recorded.
static bool add_unique_gpio(gpio_num_t number, gpio_num_t *pins, size_t *count,
    size_t capacity)
{
    if(number < 0) {
        return true;
    }

    for(size_t index = 0u; index < *count; index++) {
        if(pins[index] == number) {
            return false;
        }
    }

    if(*count >= capacity) {
        return false;
    }

    pins[(*count)++] = number;
    return true;
}

/// @brief Translate a validation status into a diagnostic string.
/// @details Every known status has a fixed user-readable message. Unknown
/// numeric values receive a fallback description.
/// @param status Validation result.
/// @return A static, non-owning pointer to the description.
const char *kct_device_configuration_validation_message(
    kct_device_configuration_validation_status status)
{
    switch(status) {
        case KCT_DEVICE_CONFIGURATION_VALID: return "Ready to use";
        case KCT_DEVICE_CONFIGURATION_INCOMPLETE:
            return "Profile is incomplete";
        case KCT_DEVICE_CONFIGURATION_UNSUPPORTED_CONTROLLER:
            return "Controller is unsupported";
        case KCT_DEVICE_CONFIGURATION_UNSUPPORTED_INTERFACE:
            return "Controller interface is unsupported";
        case KCT_DEVICE_CONFIGURATION_INVALID_GPIO:
            return "Invalid GPIO assignment";
        case KCT_DEVICE_CONFIGURATION_CONFLICTING_GPIO:
            return "GPIO assignment conflicts with another connection";
        case KCT_DEVICE_CONFIGURATION_INCOMPATIBLE_CHIP:
            return "Selected profile is incompatible with the microcontroller";
        case KCT_DEVICE_CONFIGURATION_PROFILE_CONFLICT:
            return "Selected board profiles describe incompatible hardware";
        case KCT_DEVICE_CONFIGURATION_INVALID_ARGUMENT:
            return "Invalid configuration argument";
    }

    return "Unknown validation result";
}

/// @brief Validate a device's single-port, standard I2S PCM connection.
/// @details No I2S or GPIO peripheral is allocated by this function.
kct_device_configuration_validation_status
    kct_device_configuration_validate_audio_profile(
        const kct_device_configuration_audio_configuration *audio,
        const char *configured_chip)
{
    if(audio == NULL) {
        return KCT_DEVICE_CONFIGURATION_INVALID_ARGUMENT;
    }
    if(!audio->output_enabled && !audio->input_enabled) {
        return KCT_DEVICE_CONFIGURATION_INCOMPLETE;
    }
    if(audio->interface_name == NULL ||
        strcmp(audio->interface_name, "I2S") != 0) {
        return KCT_DEVICE_CONFIGURATION_UNSUPPORTED_INTERFACE;
    }
    if(audio->i2s_port > 1u || audio->sample_rate_hertz < 8000u ||
        audio->sample_rate_hertz > 96000u ||
        (audio->bits_per_sample != 16u && audio->bits_per_sample != 32u) ||
        (audio->channels != 1u && audio->channels != 2u) ||
        audio->amplifier_enable_active_level > 1u ||
        (audio->output_enabled && audio->data_out_gpio_number < 0) ||
        (audio->input_enabled && audio->data_in_gpio_number < 0) ||
        (!audio->output_enabled && audio->data_out_gpio_number >= 0) ||
        (!audio->input_enabled && audio->data_in_gpio_number >= 0) ||
        (!audio->output_enabled &&
            audio->amplifier_enable_gpio_number >= 0)) {
        return KCT_DEVICE_CONFIGURATION_INCOMPLETE;
    }

    const gpio_num_t pins[] = {
        audio->bit_clock_gpio_number,
        audio->word_select_gpio_number,
        audio->data_out_gpio_number,
        audio->data_in_gpio_number,
        audio->master_clock_gpio_number,
        audio->amplifier_enable_gpio_number
    };
    for(size_t index = 0u; index < sizeof(pins) / sizeof(pins[0]); index++) {
        if(!kct_device_configuration_gpio_is_valid_for_chip(pins[index],
            configured_chip, index != 3u) ||
            (index < 2u && pins[index] < 0)) {
            return KCT_DEVICE_CONFIGURATION_INVALID_GPIO;
        }
        if(pins[index] < 0) {
            continue;
        }
        for(size_t earlier = 0u; earlier < index; earlier++) {
            if(pins[earlier] == pins[index]) {
                return KCT_DEVICE_CONFIGURATION_CONFLICTING_GPIO;
            }
        }
    }

    return KCT_DEVICE_CONFIGURATION_VALID;
}

/// @brief Validate the selected display and optional touch profile.
/// @details Check mandatory identity fields, configured chip, registered
/// display capabilities and geometry before testing GPIO assignments. When
/// runtime touch is enabled, verify its controller selection, I2C connection
/// and pin conflicts too.
/// @param profile Display/touch profile to validate.
/// @param detected_chip Detected chip name, or NULL to skip comparison.
/// @return The first validation failure, or VALID.
kct_device_configuration_validation_status
    kct_device_configuration_validate_display_profile(
    const kct_device_configuration_profile *profile, const char *detected_chip)
{
    if(profile == NULL) {
        return KCT_DEVICE_CONFIGURATION_INVALID_ARGUMENT;
    }

    if(profile->device_id == NULL || profile->device_id[0] == '\0' ||
       profile->microcontroller_chip == NULL ||
           profile->microcontroller_chip[0] == '\0' ||
       profile->display_controller_name == NULL || profile->display_interface
           == NULL) {
        return KCT_DEVICE_CONFIGURATION_INCOMPLETE;
    }

    if(detected_chip != NULL && !kct_device_configuration_chip_is_compatible(
        profile->microcontroller_chip, detected_chip)) {
        return KCT_DEVICE_CONFIGURATION_INCOMPATIBLE_CHIP;
    }

    // A recognised controller is not enough if its required bus is unwired.
    if(!profile->display_gpio_mapping_complete) {
        return KCT_DEVICE_CONFIGURATION_INCOMPLETE;
    }

    if(kct_device_configuration_find_display_capability(
        profile->display_controller_name) == NULL) {
        return KCT_DEVICE_CONFIGURATION_UNSUPPORTED_CONTROLLER;
    }

    // This named board supplies RGB wiring and timings in a typed C
    // description; arbitrary RGB YAML profiles remain unsupported.
    const bool waveshare_rgb =
        profile->device_model ==
            KCT_DEVICE_CONFIGURATION_MODEL_WAVESHARE_ESP32_S3_TOUCH_LCD_4B &&
        strcmp(profile->device_id,
            "waveshare_esp32_s3_touch_lcd_4b") == 0 &&
        strcmp(profile->display_controller_name, "ST7701S") == 0 &&
        strcmp(profile->display_interface, "RGB") == 0;
    if(!waveshare_rgb &&
        !kct_device_configuration_display_yaml_supports_interface(
        profile->display_controller_name, profile->display_interface)) {
        return KCT_DEVICE_CONFIGURATION_UNSUPPORTED_INTERFACE;
    }

    if(!profile->display_driver_supported || profile->panel_width_pixels ==
        0u ||
       profile->panel_height_pixels == 0u ||
       (profile->default_rotation != 0u && profile->default_rotation != 90u &&
        profile->default_rotation != 180u && profile->default_rotation !=
            270u)) {
        return KCT_DEVICE_CONFIGURATION_INCOMPLETE;
    }

    if(waveshare_rgb) {
        // Serial control lines are TCA9554 pins, not MCU GPIOs.
        // Validate the fixed board map and the shared I2C connection
        // instead of incorrectly treating expander pins as GPIOs.
        if(strcmp(profile->microcontroller_chip, "ESP32-S3") != 0 ||
            profile->display_chip_select_gpio_number != 0 ||
            profile->display_clock_gpio_number != 2 ||
            profile->display_data_out_gpio_number != 1 ||
            profile->display_data_in_gpio_number != GPIO_NUM_NC ||
            profile->display_data_command_gpio_number != GPIO_NUM_NC ||
            profile->display_qspi_data2_gpio_number != GPIO_NUM_NC ||
            profile->display_qspi_data3_gpio_number != GPIO_NUM_NC ||
            profile->display_reset_gpio_number != GPIO_NUM_NC ||
            profile->display_backlight_gpio_number != 4 ||
            profile->display_backlight_active_level != 0u ||
            profile->display_color_inversion_enabled ||
            profile->touch_controller_name == NULL ||
            strcmp(profile->touch_controller_name, "GT911") != 0 ||
            profile->touch_interface == NULL ||
            strcmp(profile->touch_interface, "I2C") != 0 ||
            profile->touch_selection !=
                KCT_DEVICE_CONFIGURATION_TOUCH_SELECTION_GT911 ||
            profile->touch_i2c_address != 0x14u ||
            profile->touch_i2c_data_gpio_number != 47 ||
            profile->touch_i2c_clock_gpio_number != 48 ||
            profile->touch_i2c_port != 0u ||
            profile->touch_i2c_clock_frequency_hertz != 100000u ||
            profile->touch_reset_gpio_number != GPIO_NUM_NC ||
            profile->touch_interrupt_gpio_number != GPIO_NUM_NC ||
            !profile->touch_runtime_supported ||
            profile->panel_width_pixels != 480u ||
            profile->panel_height_pixels != 480u ||
            profile->default_rotation != 0u ||
            !profile->integrated_main_controller ||
            profile->audio.codec_name == NULL ||
            strcmp(profile->audio.codec_name, "ES8311") != 0 ||
            !profile->audio.output_enabled ||
            profile->audio.input_enabled ||
            profile->audio.sample_rate_hertz != 48000u ||
            profile->audio.bits_per_sample != 16u ||
            profile->audio.channels != 1u ||
            profile->audio.i2s_port != 0u ||
            profile->audio.bit_clock_gpio_number != 16 ||
            profile->audio.word_select_gpio_number != 7 ||
            profile->audio.data_out_gpio_number != 6 ||
            profile->audio.master_clock_gpio_number != 5 ||
            profile->audio.amplifier_enable_gpio_number != GPIO_NUM_NC) {
            return KCT_DEVICE_CONFIGURATION_PROFILE_CONFLICT;
        }

        // Validate the remaining audio fields using the common GPIO rules.
        return kct_device_configuration_validate_audio_profile(
            &profile->audio, profile->microcontroller_chip);
    }

    // QSPI consumes four data lines; SPI uses its separate command/data pin.
    // The active bus pins are required and must all have distinct GPIOs.
    const bool quad = strcmp(profile->display_interface, "QSPI") == 0;
    const gpio_num_t bus_pins[] = {
        profile->display_chip_select_gpio_number,
        profile->display_clock_gpio_number,
        profile->display_data_out_gpio_number,
        quad ? profile->display_data_in_gpio_number :
            profile->display_data_command_gpio_number,
        quad ? profile->display_qspi_data2_gpio_number : GPIO_NUM_NC,
        quad ? profile->display_qspi_data3_gpio_number : GPIO_NUM_NC
    };

    gpio_num_t used[16];
    size_t count = 0u;
    for(size_t index = 0u; index < (quad ? 6u : 4u); index++) {
        if(!kct_device_configuration_gpio_is_valid_for_chip(bus_pins[index],
            profile->microcontroller_chip, true) ||
           bus_pins[index] < 0) {
            return KCT_DEVICE_CONFIGURATION_INVALID_GPIO;
        }
        if(!add_unique_gpio(bus_pins[index], used, &count, 16u)) {
            return KCT_DEVICE_CONFIGURATION_CONFLICTING_GPIO;
        }
    }

    // Reset and backlight may be absent, but must not reuse any active bus pin.
    const gpio_num_t optional_pins[] = {
        profile->display_reset_gpio_number,
        profile->display_backlight_gpio_number
    };

    for(size_t index = 0u; index < 2u; index++) {
        if(!kct_device_configuration_gpio_is_valid_for_chip(
            optional_pins[index], profile->microcontroller_chip, true)) {
            return KCT_DEVICE_CONFIGURATION_INVALID_GPIO;
        }

        if(!add_unique_gpio(optional_pins[index], used, &count, 16u)) {
            return KCT_DEVICE_CONFIGURATION_CONFLICTING_GPIO;
        }
    }

    const bool hardware_spi = strcmp(profile->display_interface, "SPI4") == 0;
    if((quad || hardware_spi) &&
        (profile->display_qspi_clock_frequency_hertz < 1000000u ||
         profile->display_qspi_clock_frequency_hertz > 40000000u ||
         profile->display_qspi_host > 2u)) {
        return KCT_DEVICE_CONFIGURATION_INCOMPLETE;
    }

    // Only profiles requesting runtime touch need the I2C configuration.
    // The same used-pin list also catches display/touch pin collisions.
    if(profile->touch_runtime_supported) {
        const char *selection_name = NULL;
        switch(profile->touch_selection) {
            case KCT_DEVICE_CONFIGURATION_TOUCH_SELECTION_AUTOMATIC:
                selection_name = "automatic"; break;
            case KCT_DEVICE_CONFIGURATION_TOUCH_SELECTION_GT911: selection_name
                = "gt911"; break;
            case KCT_DEVICE_CONFIGURATION_TOUCH_SELECTION_GENERIC:
                selection_name = "generic"; break;
            case KCT_DEVICE_CONFIGURATION_TOUCH_SELECTION_FT6336U:
                selection_name = "ft6336u"; break;
            case KCT_DEVICE_CONFIGURATION_TOUCH_SELECTION_CST816S:
                selection_name = "cst816s"; break;
            case KCT_DEVICE_CONFIGURATION_TOUCH_SELECTION_CST9220:
                selection_name = "cst9220"; break;
            default: break;
        }

        if(selection_name == NULL ||
            !kct_device_configuration_touch_selection_matches(
                selection_name, profile->touch_controller_name)) {
            return KCT_DEVICE_CONFIGURATION_UNSUPPORTED_CONTROLLER;
        }

        const kct_device_configuration_touch_capability *touch =
            kct_device_configuration_find_touch_capability(
                profile->touch_controller_name);
        if(touch == NULL) {
            return KCT_DEVICE_CONFIGURATION_UNSUPPORTED_CONTROLLER;
        }

        if(profile->touch_interface == NULL || strcmp(profile->touch_interface,
            "I2C") != 0) {
            return KCT_DEVICE_CONFIGURATION_UNSUPPORTED_INTERFACE;
        }

        if(!kct_device_configuration_touch_address_is_valid(
                profile->touch_controller_name, profile->touch_i2c_address) ||
           profile->touch_i2c_clock_frequency_hertz == 0u) {
            return KCT_DEVICE_CONFIGURATION_INCOMPLETE;
        }

        const gpio_num_t touch_pins[] = {
            profile->touch_i2c_data_gpio_number,
            profile->touch_i2c_clock_gpio_number,
            profile->touch_reset_gpio_number,
            profile->touch_interrupt_gpio_number
        };

        for(size_t index = 0u; index < 4u; index++) {
            if(!kct_device_configuration_gpio_is_valid_for_chip(
                    touch_pins[index], profile->microcontroller_chip, index !=
                        3u) ||
               (index < 2u && touch_pins[index] < 0)) {
                return KCT_DEVICE_CONFIGURATION_INVALID_GPIO;
            }

            if(!add_unique_gpio(touch_pins[index], used, &count, 16u)) {
                return KCT_DEVICE_CONFIGURATION_CONFLICTING_GPIO;
            }
        }
    }

    // The same physical screen board may also carry an I2S amplifier.
    // Reject any overlap with display or touch connections before starting.
    if(profile->audio.output_enabled || profile->audio.input_enabled) {
        kct_device_configuration_validation_status audio_result =
            kct_device_configuration_validate_audio_profile(&profile->audio,
                profile->microcontroller_chip);
        if(audio_result != KCT_DEVICE_CONFIGURATION_VALID) {
            return audio_result;
        }
        const gpio_num_t audio_pins[] = {
            profile->audio.bit_clock_gpio_number,
            profile->audio.word_select_gpio_number,
            profile->audio.data_out_gpio_number,
            profile->audio.data_in_gpio_number,
            profile->audio.master_clock_gpio_number,
            profile->audio.amplifier_enable_gpio_number
        };
        for(size_t a = 0u; a < sizeof(audio_pins) /
            sizeof(audio_pins[0]); a++) {
            if(audio_pins[a] < 0) {
                continue;
            }
            for(size_t d = 0u; d < count; d++) {
                if(audio_pins[a] == used[d]) {
                    return KCT_DEVICE_CONFIGURATION_CONFLICTING_GPIO;
                }
            }
        }
    }

    return KCT_DEVICE_CONFIGURATION_VALID;
}

/// @brief Validate an MCU-board profile and its declared pins.
/// @details The named board enum must agree with the device id; all mapped and
/// fixed GPIOs are range-checked. A generic template is deliberately reported
/// as incomplete.
/// @param profile MCU-board profile to validate.
/// @param detected_chip Detected chip name, or NULL to skip comparison.
/// @return The first validation failure, or VALID.
kct_device_configuration_validation_status
    kct_device_configuration_validate_mcu_board_profile(
    const kct_device_configuration_mcu_controller_boards_build_configuration
        *profile,
    const char *detected_chip)
{
    if(profile == NULL) {
        return KCT_DEVICE_CONFIGURATION_INVALID_ARGUMENT;
    }

    if(profile->device_id == NULL || profile->device_id[0] == '\0' ||
       profile->microcontroller_chip == NULL ||
           profile->microcontroller_chip[0] == '\0') {
        return KCT_DEVICE_CONFIGURATION_INCOMPLETE;
    }

    if(detected_chip != NULL && !kct_device_configuration_chip_is_compatible(
        profile->microcontroller_chip, detected_chip)) {
        return KCT_DEVICE_CONFIGURATION_INCOMPATIBLE_CHIP;
    }

    // Wireless capability is declared by YAML. It never means that the
    // Wi-Fi or ESP-NOW driver has already been started.
    if(profile->esp_now_support != KCT_MCU_CONTROLLER_BOARDS_ESP_NOW_AUTO &&
        profile->esp_now_support !=
            KCT_MCU_CONTROLLER_BOARDS_ESP_NOW_SUPPORTED &&
        profile->esp_now_support !=
            KCT_MCU_CONTROLLER_BOARDS_ESP_NOW_NOT_SUPPORTED) {
        return KCT_DEVICE_CONFIGURATION_PROFILE_CONFLICT;
    }

    // Storage host identity is a profile choice, not inferred from SPI
    // peripheral counts. Invalid enum values are configuration errors.
    if(profile->sd_card_spi_host !=
            KCT_MCU_CONTROLLER_BOARDS_SD_CARD_SPI_HOST_NONE &&
        profile->sd_card_spi_host !=
            KCT_MCU_CONTROLLER_BOARDS_SD_CARD_SPI_HOST_SPI2 &&
        profile->sd_card_spi_host !=
            KCT_MCU_CONTROLLER_BOARDS_SD_CARD_SPI_HOST_SPI3) {
        return KCT_DEVICE_CONFIGURATION_PROFILE_CONFLICT;
    }

    // A board capability is an expectation, not proof of a started radio.
    const kct_mcu_controller_boards_wireless_support wireless[] = {
        profile->wifi_support, profile->bluetooth_classic_support,
        profile->bluetooth_ble_support
    };
    for(size_t i = 0u; i < 3u; ++i) {
        if(wireless[i] != KCT_MCU_CONTROLLER_BOARDS_WIRELESS_AUTO &&
            wireless[i] != KCT_MCU_CONTROLLER_BOARDS_WIRELESS_SUPPORTED &&
            wireless[i] != KCT_MCU_CONTROLLER_BOARDS_WIRELESS_NOT_SUPPORTED) {
            return KCT_DEVICE_CONFIGURATION_PROFILE_CONFLICT;
        }
    }
    if(strcmp(profile->microcontroller_chip, "ESP32-S3") == 0 &&
        profile->bluetooth_classic_support ==
            KCT_MCU_CONTROLLER_BOARDS_WIRELESS_SUPPORTED) {
        return KCT_DEVICE_CONFIGURATION_PROFILE_CONFLICT;
    }

    // A named MCU model must agree with the generated profile identifier.
    if((profile->board_model == KCT_MCU_CONTROLLER_BOARDS_MODEL_ESPDUINO_S3 &&
        strcmp(profile->device_id, "espduino_s3") != 0) ||
       (profile->board_model ==
           KCT_MCU_CONTROLLER_BOARDS_MODEL_KEYESTUDIO_ESP32_S3_PRO &&
        strcmp(profile->device_id, "keyestudio_esp32_s3_pro") != 0) ||
       (profile->board_model ==
           KCT_MCU_CONTROLLER_BOARDS_MODEL_GUITION_JC4827W543C &&
        strcmp(profile->device_id, "guition_jc4827w543c") != 0) ||
       (profile->board_model ==
           KCT_MCU_CONTROLLER_BOARDS_MODEL_WAVESHARE_ESP32_S3_TOUCH_LCD_4B &&
        strcmp(profile->device_id,
            "waveshare_esp32_s3_touch_lcd_4b") != 0) ||
       (profile->board_model != KCT_MCU_CONTROLLER_BOARDS_MODEL_ESPDUINO_S3 &&
        profile->board_model !=
            KCT_MCU_CONTROLLER_BOARDS_MODEL_KEYESTUDIO_ESP32_S3_PRO &&
        profile->board_model !=
            KCT_MCU_CONTROLLER_BOARDS_MODEL_GUITION_JC4827W543C &&
        profile->board_model !=
            KCT_MCU_CONTROLLER_BOARDS_MODEL_WAVESHARE_ESP32_S3_TOUCH_LCD_4B &&
        profile->board_model != KCT_MCU_CONTROLLER_BOARDS_MODEL_GENERIC)) {
        return KCT_DEVICE_CONFIGURATION_PROFILE_CONFLICT;
    }

    size_t index; ///< Iterator to be used in subsequent for loops.

    // Header aliases may legitimately repeat a physical pin or share an
    // onboard peripheral; this routine checks ranges, not uniqueness.
    const kct_mcu_controller_boards_pin_mapping *pins = &profile->pin_mapping;
    for(size_t index = 0u; index < KCT_MCU_CONTROLLER_BOARDS_DIGITAL_PIN_COUNT;
        index++) {
        if(!kct_device_configuration_gpio_is_valid_for_chip(
                pins->digital_gpio_numbers[index],
                    profile->microcontroller_chip, false)) {
            return KCT_DEVICE_CONFIGURATION_INVALID_GPIO;
        }
    }

    for(index = 0u; index < KCT_MCU_CONTROLLER_BOARDS_ANALOG_PIN_COUNT;
        index++) {
        if(!kct_device_configuration_gpio_is_valid_for_chip(
                pins->analog_gpio_numbers[index],
                    profile->microcontroller_chip, false)) {
            return KCT_DEVICE_CONFIGURATION_INVALID_GPIO;
        }
    }

    const gpio_num_t optional_pins[] = {
        pins->i2c_data_gpio_number, pins->i2c_clock_gpio_number,
        pins->spi_chip_select_gpio_number, pins->spi_clock_gpio_number,
        pins->spi_controller_out_gpio_number,
            pins->spi_controller_in_gpio_number,
        pins->uart_transmit_gpio_number, pins->uart_receive_gpio_number,
        pins->onboard_led_gpio_number
    };

    for(index = 0u; index < sizeof(optional_pins) / sizeof(optional_pins[0]);
        index++) {
        if(!kct_device_configuration_gpio_is_valid_for_chip(
            optional_pins[index], profile->microcontroller_chip, true)) {
            return KCT_DEVICE_CONFIGURATION_INVALID_GPIO;
        }
    }

    for(index = 0u; index < KCT_MCU_CONTROLLER_BOARDS_FIXED_GPIO_COUNT;
        index++) {
        if(!kct_device_configuration_gpio_is_valid_for_chip(
                profile->fixed_gpio_numbers[index],
                    profile->microcontroller_chip, false)) {
            return KCT_DEVICE_CONFIGURATION_INVALID_GPIO;
        }
    }

    // An SD-card SPI host has meaning only with all four SD signals.
    // This catches incomplete hand-constructed profiles as well as YAML
    // profiles, without relying on any SPI peripheral-count macros.
    size_t sd_pins_present = 0u;
    for(index = KCT_MCU_CONTROLLER_BOARDS_FIXED_GPIO_SD_CARD_CHIP_SELECT;
        index <= KCT_MCU_CONTROLLER_BOARDS_FIXED_GPIO_SD_CARD_DATA_ZERO;
        index++) {
        if(profile->fixed_gpio_numbers[index] >= 0) {
            sd_pins_present++;
        }
    }
    if((profile->sd_card_spi_host ==
            KCT_MCU_CONTROLLER_BOARDS_SD_CARD_SPI_HOST_NONE &&
            sd_pins_present != 0u) ||
       (profile->sd_card_spi_host !=
            KCT_MCU_CONTROLLER_BOARDS_SD_CARD_SPI_HOST_NONE &&
            sd_pins_present != 4u)) {
        return KCT_DEVICE_CONFIGURATION_INCOMPLETE;
    }

    // A generic board is a pinout template, not a hardware-verified profile.
    if(profile->board_model == KCT_MCU_CONTROLLER_BOARDS_MODEL_GENERIC) {
        return KCT_DEVICE_CONFIGURATION_INCOMPLETE;
    }

    return KCT_DEVICE_CONFIGURATION_VALID;
}

/// @brief Check the two profiles together for incompatible hardware.
/// @details A display profile marked as integrated cannot describe a different
/// named MCU board. Then compare chip requirements, validate each profile and
/// check display pins against documented fixed-purpose board signals.
/// @param profiles Active display and board profile pair.
/// @param detected_chip Detected chip name, or NULL to skip comparison.
/// @return The first compatibility or validation failure, or VALID.
kct_device_configuration_validation_status
    kct_device_configuration_validate_profiles(
    const kct_device_configuration_active_profiles *profiles,
        const char *detected_chip)
{
    if(profiles == NULL || profiles->display == NULL || profiles->mcu_board ==
        NULL) {
        return KCT_DEVICE_CONFIGURATION_INVALID_ARGUMENT;
    }

    const kct_device_configuration_profile *display = profiles->display;
    const kct_device_configuration_mcu_controller_boards_build_configuration
        *board = profiles->mcu_board;
    // An integrated display/MCU device cannot simultaneously be a different
    // named board.
    if(display->integrated_main_controller && display->device_id != NULL &&
       board->device_id != NULL &&
       strcmp(display->device_id, "generic") != 0 &&
       board->board_model != KCT_MCU_CONTROLLER_BOARDS_MODEL_GENERIC &&
       strcmp(display->device_id, board->device_id) != 0) {
        return KCT_DEVICE_CONFIGURATION_PROFILE_CONFLICT;
    }

    // Two explicit chip requirements must agree even when a physical chip
    // name was not provided by the caller for runtime comparison.
    if(display->microcontroller_chip != NULL && board->microcontroller_chip !=
        NULL &&
       strcmp(display->microcontroller_chip, "any") != 0 &&
       strcmp(board->microcontroller_chip, "any") != 0 &&
       !kct_device_configuration_chip_is_compatible(
           display->microcontroller_chip, board->microcontroller_chip)) {
        return KCT_DEVICE_CONFIGURATION_INCOMPATIBLE_CHIP;
    }

    kct_device_configuration_validation_status result =
        kct_device_configuration_validate_display_profile(display,
            detected_chip);
    if(result != KCT_DEVICE_CONFIGURATION_VALID) {
        return result;
    }

    result = kct_device_configuration_validate_mcu_board_profile(board,
        detected_chip);
    if(result != KCT_DEVICE_CONFIGURATION_VALID) {
        return result;
    }

    // Only documented fixed-purpose board connections are reserved. Logical
    // D/A connector aliases are excluded: applications may choose to use them.
    const gpio_num_t display_bus[] = {
        display->display_chip_select_gpio_number,
        display->display_clock_gpio_number,
        display->display_data_out_gpio_number,
        display->display_data_in_gpio_number,
        display->display_data_command_gpio_number,
        display->display_qspi_data2_gpio_number,
        display->display_qspi_data3_gpio_number,
        display->display_reset_gpio_number,
        display->display_backlight_gpio_number
    };

    const bool waveshare_expander_pins = display->device_model ==
        KCT_DEVICE_CONFIGURATION_MODEL_WAVESHARE_ESP32_S3_TOUCH_LCD_4B;
    for(size_t i = 0u; i < sizeof(display_bus) / sizeof(display_bus[0]); i++) {
        // The first three addresses belong to the TCA9554, not MCU GPIOs.
        if(waveshare_expander_pins && i < 3u) {
            continue;
        }

        if(display_bus[i] < 0) {
            continue;
        }
        for(size_t j = 0u; j < KCT_MCU_CONTROLLER_BOARDS_FIXED_GPIO_COUNT; j++)
            {
            if(display_bus[i] == board->fixed_gpio_numbers[j]) {
                return KCT_DEVICE_CONFIGURATION_CONFLICTING_GPIO;
            }
        }

        if(display_bus[i] == board->pin_mapping.onboard_led_gpio_number ||
           display_bus[i] == board->pin_mapping.uart_transmit_gpio_number ||
           display_bus[i] == board->pin_mapping.uart_receive_gpio_number) {
            return KCT_DEVICE_CONFIGURATION_CONFLICTING_GPIO;
        }
    }

    if(display->audio.output_enabled || display->audio.input_enabled) {
        const gpio_num_t audio_pins[] = {
            display->audio.bit_clock_gpio_number,
            display->audio.word_select_gpio_number,
            display->audio.data_out_gpio_number,
            display->audio.data_in_gpio_number,
            display->audio.master_clock_gpio_number,
            display->audio.amplifier_enable_gpio_number
        };
        for(size_t a = 0u; a < sizeof(audio_pins) /
            sizeof(audio_pins[0]); a++) {
            if(audio_pins[a] < 0) {
                continue;
            }
            for(size_t f = 0u; f < KCT_MCU_CONTROLLER_BOARDS_FIXED_GPIO_COUNT;
                f++) {
                if(audio_pins[a] == board->fixed_gpio_numbers[f]) {
                    return KCT_DEVICE_CONFIGURATION_CONFLICTING_GPIO;
                }
            }
            if(audio_pins[a] == board->pin_mapping.onboard_led_gpio_number ||
                audio_pins[a] == board->pin_mapping.uart_transmit_gpio_number ||
                audio_pins[a] == board->pin_mapping.uart_receive_gpio_number) {
                return KCT_DEVICE_CONFIGURATION_CONFLICTING_GPIO;
            }
        }
    }

    return KCT_DEVICE_CONFIGURATION_VALID;
}

// End of file.
