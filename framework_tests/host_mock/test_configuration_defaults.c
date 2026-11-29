///
/// @file test_configuration_defaults.c
///
/// @brief Ensure motor and CNC templates leave every physical pin unassigned.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

// Verify that motor and CNC defaults cannot drive arbitrary pins before
// explicit configuration. A safe template leaves pin ownership with the caller.
// These checks distinguish a safe default configuration from an operational
// hardware configuration. Unassigned GPIO values and polarity defaults are
// public contract details, not usable wiring selected by a board.

#include <assert.h>

#include "kct_cnc_shield.h"
#include "kct_motor_driver.h"

/// @brief Validate safe defaults and borrowed configuration accessors.
/// @details The returned structs must remain safe to copy and edit before
/// explicit GPIO assignment.
int main(void)
{
    // A safe factory configuration must not claim any GPIO.
    // Also confirm default pulse and polarity choices stay explicit.
    kct_motor_driver_configuration motor_configuration = {0};
    kct_cnc_shield_configuration cnc_configuration = {0};

    // GPIO_NUM_NC means that the application must choose a real pin first.
    assert(kct_motor_driver_get_default_configuration(
        KCT_MOTOR_DRIVER_DRV8825, &motor_configuration) == ESP_OK);
    assert(motor_configuration.step_gpio_number == GPIO_NUM_NC);
    assert(motor_configuration.direction_gpio_number == GPIO_NUM_NC);
    assert(motor_configuration.enable_gpio_number == GPIO_NUM_NC);
    assert(motor_configuration.microstep_one_gpio_number == GPIO_NUM_NC);
    assert(motor_configuration.pwm_channel_one_configuration.gpio_num ==
        GPIO_NUM_NC);
    assert(motor_configuration.pwm_channel_two_configuration.gpio_num ==
        GPIO_NUM_NC);
    assert(motor_configuration.step_active_high);
    assert(!motor_configuration.enable_active_high);

    assert(kct_motor_driver_get_default_configuration(
        KCT_MOTOR_DRIVER_TB6612FNG, &motor_configuration) == ESP_OK);
    assert(motor_configuration.standby_gpio_number == GPIO_NUM_NC);
    assert(motor_configuration.motor_one_input_one_gpio_number == GPIO_NUM_NC);
    assert(motor_configuration.motor_two_input_two_gpio_number == GPIO_NUM_NC);
    assert(motor_configuration.pwm_timer_configuration.freq_hz == 20000u);
    assert(kct_motor_driver_get_default_configuration(
        KCT_MOTOR_DRIVER_A4988, NULL) == ESP_ERR_INVALID_ARG);

    assert(kct_cnc_shield_get_default_configuration(
        KCT_CNC_SHIELD_CNC_V3, KCT_MOTOR_DRIVER_A4988, &cnc_configuration) ==
            ESP_OK);
    assert(cnc_configuration.shared_enable_gpio_number == GPIO_NUM_NC);
    assert(!cnc_configuration.x_axis.axis_enabled);
    assert(!cnc_configuration.y_axis.axis_enabled);
    assert(cnc_configuration.x_axis.step_gpio_number == GPIO_NUM_NC);
    assert(cnc_configuration.x_axis.direction_gpio_number == GPIO_NUM_NC);
    assert(cnc_configuration.a_axis.maximum_limit_gpio_number == GPIO_NUM_NC);
    assert(cnc_configuration.step_pulse_high_microseconds == 5u);
    assert(kct_cnc_shield_get_default_configuration(
        KCT_CNC_SHIELD_CNC_V3, KCT_MOTOR_DRIVER_TB6612FNG,
        &cnc_configuration) == ESP_ERR_INVALID_ARG);

    kct_motor_driver motor = {0};
    assert(kct_motor_driver_get_configuration(&motor) == NULL);
    motor.initialized = true;
    motor.configuration = motor_configuration;
    assert(kct_motor_driver_get_configuration(&motor) == &motor.configuration);

    kct_cnc_shield shield = {0};
    assert(kct_cnc_shield_get_configuration(&shield) == NULL);
    shield.initialized = true;
    shield.configuration = cnc_configuration;
    assert(kct_cnc_shield_get_configuration(&shield) == &shield.configuration);

    return 0;
}

// End of file.
