///
/// @file kct_device_configuration_gpio.c
///
/// @brief Shared range rules for YAML-declared GPIOs, independent of ESP-IDF.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <stddef.h>
#include <string.h>

#include "kct_device_configuration_gpio.h"

/// @brief Validate an optional pin, including the unavailable ESP32-S3 pads.
bool kct_device_configuration_gpio_is_valid_for_chip(
    gpio_num_t gpio_number,
    const char *chip,
    bool output_required)
{
    if(gpio_number == GPIO_NUM_NC) {
        return true;
    }

    if(gpio_number < 0 || gpio_number > 63) {
        return false;
    }

    if(chip != NULL && strcmp(chip, "ESP32-S3") == 0) {
        if(gpio_number > 48 || (gpio_number >= 22 && gpio_number <= 25)) {
            return false;
        }

        // ESP32-S3 GPIO46 has no output capability. GPIO45 is a strapping
        // pin;
        // its electrical suitability must still be checked for each board.
        if(output_required && gpio_number == 46) {
            return false;
        }
    }

    return true;
}

// End of file.
