///
/// @file gpio.h
///
/// @brief Minimal GPIO type, constant and function declarations for host
/// regression tests.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once
// GPIO values and configuration flags here are compile-time stand-ins. No mock
// API in this header claims to set a physical pin.

#include <stdint.h>
#include <stdio.h>

#include "esp_err.h"

/// @brief Model the ESP-IDF GPIO enumeration without driving actual pins.
/// @details Using an enum catches struct layout assumptions involving an 8-bit
/// GPIO type.
/// These constants do not replace the target's physical pad and routing checks.
typedef enum {
    GPIO_NUM_NC = -1,
    GPIO_NUM_MAX = 64
} gpio_num_t;

enum {
    GPIO_MODE_OUTPUT = 2,
    GPIO_MODE_INPUT = 1,
    GPIO_PULLUP_ONLY = 1
};

/// @brief Track GPIO direction and output state for bus, motor, and reset
/// assertions.
/// @details Implementations live in the test executables and may inject
/// failures.
esp_err_t gpio_set_direction(gpio_num_t pin, int mode);
esp_err_t gpio_set_level(gpio_num_t pin, unsigned int level);
esp_err_t gpio_reset_pin(gpio_num_t pin);
esp_err_t gpio_set_pull_mode(gpio_num_t pin, int mode);
int gpio_get_level(gpio_num_t pin);

/// @brief Additional pin-bitmap GPIO configuration for reset-sequence tests.
// Minimal subset for GT911 reset-sequence host tests.
enum {
    GPIO_PULLUP_DISABLE = 0,
    GPIO_PULLDOWN_DISABLE = 0,
    GPIO_INTR_DISABLE = 0
};

/// @brief Check that the GPIO exists on the simulated ESP32-S3.
static inline int GPIO_IS_VALID_GPIO(gpio_num_t pin)
{
    return pin >= 0 && pin < 49 && !(pin >= 22 && pin <= 25);
}

/// @brief Check the output-capable GPIO range modelled by the host mock.
static inline int GPIO_IS_VALID_OUTPUT_GPIO(gpio_num_t pin)
{
    return GPIO_IS_VALID_GPIO(pin) && pin != 46;
}

/// @brief Record the pin mask, mode and pull settings requested by reset
/// drivers.
typedef struct {
    uint64_t pin_bit_mask;
    int mode;
    int pull_up_en;
    int pull_down_en;
    int intr_type;
} gpio_config_t;

/// @brief Capture the requested mode of one or more GPIOs for timing tests.
esp_err_t gpio_config(const gpio_config_t *config);

/// @brief Host declaration of ESP-IDF's GPIO configuration inspector.
esp_err_t gpio_dump_io_configuration(FILE *output, uint64_t pins);

// End of file.
