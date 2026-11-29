///
/// @file test_gpio_types.c
///
/// @brief Catch GPIO types drifting away from ESP-IDF gpio_num_t across
/// components.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

// Compile-time type assertions catch accidental changes to public pin
// declarations. They fail during compilation rather than waiting for a device
// test.
// Compile-time type assertions reject accidental changes to GPIO fields in
// public configurations. _Generic compares types without evaluating hardware
// expressions or requiring a runnable target.

#include <stdbool.h>
#include <stdint.h>

#include "driver/gpio.h"

#include "kct_device_configuration_display_controllers.h"
#include "kct_device_configuration_capabilities.h"
#include "kct_device_configuration_gpio.h"
#include "kct_device_configuration_mcu_controller_boards.h"
#include "kct_display_controllers.h"
#include "kct_touch_controllers.h"
#include "kct_touch_display_controller.h"
#include "kct_esp_microcontrollers.h"
#include "kct_motor_driver.h"
#include "kct_cnc_shield.h"

// A configured address can be -1, whereas addresses passed to I2C APIs use
// uint8_t.
// Check both public fixed-width storage fields so they cannot drift back to
// int.
_Static_assert(_Generic(((
    kct_device_configuration_profile){0}).touch_i2c_address,
    int8_t: 1, default: 0), "touch profile I2C address must be int8_t");
_Static_assert(_Generic(((
    kct_device_configuration_touch_capability){0}).fixed_i2c_address,
    int8_t: 1, default: 0), "fixed touch I2C address must be int8_t");

// _Generic checks both public fields and function types without relying on
// target-specific enum sizes or introducing preprocessor definition macros.
_Static_assert(_Generic(((
    kct_device_configuration_profile){0}).display_chip_select_gpio_number,
    gpio_num_t: 1, default: 0), "display profile GPIO must be gpio_num_t");
_Static_assert(_Generic(((
    kct_device_configuration_profile){0}).touch_interrupt_gpio_number,
    gpio_num_t: 1, default: 0), "touch profile GPIO must be gpio_num_t");
_Static_assert(
    _Generic(
        ((kct_device_configuration_mcu_controller_boards_build_configuration)
            {0}).pin_mapping.i2c_data_gpio_number,
        gpio_num_t: 1, default: 0),
    "MCU board GPIO must be gpio_num_t");
_Static_assert(_Generic(((
    kct_display_controllers_configuration){0}).reset_gpio_number,
    gpio_num_t: 1, default: 0), "display GPIO must be gpio_num_t");
_Static_assert(_Generic(((
    kct_touch_controllers_build_configuration){0}).reset_gpio_number,
    gpio_num_t: 1, default: 0), "touch build GPIO must be gpio_num_t");
_Static_assert(_Generic(((
    kct_touch_display_controller_configuration){0}).gt911_reset_gpio_number,
    gpio_num_t: 1, default: 0),
        "integrated touch reset GPIO must be gpio_num_t");
_Static_assert(_Generic(((
    kct_motor_driver_configuration){0}).enable_gpio_number,
    gpio_num_t: 1, default: 0), "motor GPIO must be gpio_num_t");
_Static_assert(_Generic(((kct_cnc_axis_configuration){0}).step_gpio_number,
    gpio_num_t: 1, default: 0), "CNC GPIO must be gpio_num_t");

_Static_assert(_Generic(&kct_touch_controllers_gt911_prepare,
    esp_err_t (*)(gpio_num_t, gpio_num_t, uint8_t): 1, default: 0),
    "GT911 reset API must accept gpio_num_t");
_Static_assert(_Generic(&kct_touch_controllers_ft6336u_prepare,
    esp_err_t (*)(gpio_num_t): 1, default: 0),
    "FT6336U reset API must accept gpio_num_t");
_Static_assert(_Generic(&kct_touch_controllers_cst816s_prepare,
    esp_err_t (*)(gpio_num_t): 1, default: 0),
    "CST816S reset API must accept gpio_num_t");
_Static_assert(_Generic(&kct_device_configuration_gpio_is_valid_for_chip,
    bool (*)(gpio_num_t, const char *, bool): 1, default: 0),
    "configuration GPIO validation must accept gpio_num_t");
_Static_assert(_Generic(&kct_esp_microcontrollers_gpio_is_usable,
    bool (*)(gpio_num_t, bool): 1, default: 0),
    "microcontroller GPIO validation must accept gpio_num_t");

// End of file.
