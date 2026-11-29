///
/// @file kct_device_configuration_pin_claims.c
///
/// @brief Check live peripheral pin plans before starting hardware.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <stddef.h>
#include <string.h>

#include "kct_device_configuration.h"

/// @brief Share only the same signal of an I2C bus.
static bool kct_pin_claims_can_share(
    kct_device_configuration_pin_role first,
    kct_device_configuration_pin_role second)
{
    return first == second && first != KCT_DEVICE_CONFIGURATION_PIN_EXCLUSIVE;
}

kct_device_configuration_validation_status
    kct_device_configuration_check_gpio_claims(
        const kct_device_configuration_pin_claim *claims, size_t count,
        kct_device_configuration_pin_conflict *conflict)
{
    if(conflict != NULL) {
        *conflict = (kct_device_configuration_pin_conflict){0};
        conflict->gpio = GPIO_NUM_NC;
    }
    if(count > 0u && claims == NULL) {
        return KCT_DEVICE_CONFIGURATION_INVALID_ARGUMENT;
    }
    for(size_t first = 0u; first < count; first++) {
        if(claims[first].gpio < 0) {
            continue;
        }
        if(claims[first].owner == NULL) {
            return KCT_DEVICE_CONFIGURATION_INVALID_ARGUMENT;
        }
        for(size_t second = 0u; second < first; second++) {
            if(claims[first].gpio != claims[second].gpio ||
                kct_pin_claims_can_share(claims[first].role,
                    claims[second].role)) {
                continue;
            }

            if(conflict != NULL) {
                conflict->gpio = claims[first].gpio;
                conflict->first_owner = claims[second].owner;
                conflict->second_owner = claims[first].owner;
            }

            return KCT_DEVICE_CONFIGURATION_CONFLICTING_GPIO;
        }
    }

    return KCT_DEVICE_CONFIGURATION_VALID;
}

/// @brief Append a pin to a fixed list with no heap allocation.
static bool kct_pin_claims_add(kct_device_configuration_pin_claim *claims,
    size_t *count, gpio_num_t gpio, kct_device_configuration_pin_role role,
    const char *owner)
{
    if(gpio < 0) {
        return true;
    }

    if(*count >= 24u) {
        return false;
    }

    claims[*count] = (kct_device_configuration_pin_claim){gpio, role, owner};
    (*count)++;

    return true;
}

kct_device_configuration_validation_status
    kct_device_configuration_check_active_peripherals(
        const kct_device_configuration_active_profiles *profiles,
        bool use_sdcard, bool use_usb, bool use_audio,
        kct_device_configuration_pin_conflict *conflict)
{
    if(profiles == NULL || profiles->display == NULL ||
        profiles->mcu_board == NULL) {
        return KCT_DEVICE_CONFIGURATION_INVALID_ARGUMENT;
    }

    const kct_device_configuration_profile *display = profiles->display;
    const kct_device_configuration_mcu_controller_boards_build_configuration
        *board = profiles->mcu_board;
    kct_device_configuration_pin_claim claims[24] = {0};
    size_t count = 0u;
    // The display bus has exclusive control of its clock and data lines.
    const bool quad = display->display_interface != NULL &&
        strcmp(display->display_interface, "QSPI") == 0;
    const gpio_num_t screen[] = {
        display->display_chip_select_gpio_number,
        display->display_clock_gpio_number,
        display->display_data_out_gpio_number,
        quad ? display->display_data_in_gpio_number :
            display->display_data_command_gpio_number,
        quad ? display->display_qspi_data2_gpio_number : GPIO_NUM_NC,
        quad ? display->display_qspi_data3_gpio_number : GPIO_NUM_NC,
        display->display_reset_gpio_number,
        display->display_backlight_gpio_number
    };

    for(size_t index = 0u; index < 8u; index++) {
        if(!kct_pin_claims_add(claims, &count, screen[index],
            KCT_DEVICE_CONFIGURATION_PIN_EXCLUSIVE, "Display")) {
            return KCT_DEVICE_CONFIGURATION_INVALID_ARGUMENT;
        }
    }

    if(display->touch_runtime_supported) {
        if(!kct_pin_claims_add(claims, &count,
                display->touch_i2c_data_gpio_number,
                KCT_DEVICE_CONFIGURATION_PIN_I2C_DATA, "Touch I2C data") ||
           !kct_pin_claims_add(claims, &count,
                display->touch_i2c_clock_gpio_number,
                KCT_DEVICE_CONFIGURATION_PIN_I2C_CLOCK, "Touch I2C clock") ||
           !kct_pin_claims_add(claims, &count,
                display->touch_reset_gpio_number,
                KCT_DEVICE_CONFIGURATION_PIN_EXCLUSIVE, "Touch reset") ||
           !kct_pin_claims_add(claims, &count,
                display->touch_interrupt_gpio_number,
                KCT_DEVICE_CONFIGURATION_PIN_EXCLUSIVE, "Touch interrupt")) {
            return KCT_DEVICE_CONFIGURATION_INVALID_ARGUMENT;
        }
    }
    const gpio_num_t *fixed = board->fixed_gpio_numbers;
    if(use_sdcard) {
        const char *names[] = {
            "SD card chip select", "SD card command",
            "SD card clock", "SD card data"
        };

        for(size_t index = 0u; index < 4u; index++) {
            if(!kct_pin_claims_add(claims, &count,
                fixed[KCT_MCU_CONTROLLER_BOARDS_FIXED_GPIO_SD_CARD_CHIP_SELECT
                    + index], KCT_DEVICE_CONFIGURATION_PIN_EXCLUSIVE,
                names[index])) {
                return KCT_DEVICE_CONFIGURATION_INVALID_ARGUMENT;
            }
        }
    }

    if(use_usb) {
        if(!kct_pin_claims_add(claims, &count,
                fixed[KCT_MCU_CONTROLLER_BOARDS_FIXED_GPIO_USB_DATA_PLUS],
                KCT_DEVICE_CONFIGURATION_PIN_EXCLUSIVE, "USB data plus") ||
           !kct_pin_claims_add(claims, &count,
                fixed[KCT_MCU_CONTROLLER_BOARDS_FIXED_GPIO_USB_DATA_MINUS],
                KCT_DEVICE_CONFIGURATION_PIN_EXCLUSIVE, "USB data minus")) {
            return KCT_DEVICE_CONFIGURATION_INVALID_ARGUMENT;
        }
    }

    // Audio shares one BCLK/WS pair across its optional TX and RX data lines.
    // None of these I2S connections may overlap a display or storage signal.
    if(use_audio) {
        if(!display->audio.output_enabled && !display->audio.input_enabled) {
            return KCT_DEVICE_CONFIGURATION_INCOMPLETE;
        }
        const kct_device_configuration_validation_status valid_audio =
            kct_device_configuration_validate_audio_profile(&display->audio,
                display->microcontroller_chip);
        if(valid_audio != KCT_DEVICE_CONFIGURATION_VALID) {
            return valid_audio;
        }
        const gpio_num_t audio_pins[] = {
            display->audio.bit_clock_gpio_number,
            display->audio.word_select_gpio_number,
            display->audio.data_out_gpio_number,
            display->audio.data_in_gpio_number,
            display->audio.master_clock_gpio_number,
            display->audio.amplifier_enable_gpio_number
        };
        const char *const names[] = {
            "I2S bit clock", "I2S word select", "I2S output",
            "I2S input", "I2S master clock", "Audio amplifier enable"
        };
        for(size_t index = 0u; index < sizeof(audio_pins) /
            sizeof(audio_pins[0]); index++) {
            if(!kct_pin_claims_add(claims, &count, audio_pins[index],
                KCT_DEVICE_CONFIGURATION_PIN_EXCLUSIVE, names[index])) {
                return KCT_DEVICE_CONFIGURATION_INVALID_ARGUMENT;
            }
        }
    }

    return kct_device_configuration_check_gpio_claims(claims, count,
        conflict);
}

// End of file.
