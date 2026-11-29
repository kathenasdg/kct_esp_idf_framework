///
/// @file kct_motor_driver.c
///
/// @brief Implements stepper and DC motor-driver control, PWM ownership, and
/// TMC2208 framing.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <string.h>

#include "esp_rom_sys.h"

#include "kct_motor_driver.h"

enum {
    KCT_MOTOR_DRIVER_MAXIMUM_CONFIGURED_GPIO_COUNT = 7
};

/// @brief Checks whether a GPIO value is within the active ESP-IDF target
/// range.
/// @param gpio_number GPIO number being validated or assigned.
/// @return true or false according to the documented predicate.
static bool kct_motor_driver_gpio_is_valid(gpio_num_t gpio_number)
{
    return gpio_number >= 0 && gpio_number < GPIO_NUM_MAX;
}

/// @brief Accepts an available GPIO or the explicit unassigned sentinel.
/// @param gpio_number GPIO number being validated or assigned.
/// @return true or false according to the documented predicate.
static bool kct_motor_driver_gpio_is_valid_or_unassigned(gpio_num_t gpio_number)
{
    return gpio_number == GPIO_NUM_NC ||
        kct_motor_driver_gpio_is_valid(gpio_number);
}

/// @brief Adds one required GPIO while rejecting duplicate assignments.
/// @param gpio_number GPIO number being validated or assigned.
/// @param configured_gpio_numbers Array receiving GPIO numbers already reserved
/// by the configuration.
/// @param configured_gpio_count Current number of entries in the GPIO
/// validation array.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
static esp_err_t kct_motor_driver_add_unique_gpio(
    gpio_num_t gpio_number,
    gpio_num_t
        configured_gpio_numbers[KCT_MOTOR_DRIVER_MAXIMUM_CONFIGURED_GPIO_COUNT],
    size_t *configured_gpio_count)
{
    if(!kct_motor_driver_gpio_is_valid(gpio_number) || configured_gpio_count ==
        NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    for(size_t gpio_index = 0u; gpio_index < *configured_gpio_count;
        gpio_index++) {
        if(configured_gpio_numbers[gpio_index] == gpio_number) {
            return ESP_ERR_INVALID_ARG;
        }
    }

    if(*configured_gpio_count >=
        KCT_MOTOR_DRIVER_MAXIMUM_CONFIGURED_GPIO_COUNT) {
        return ESP_ERR_INVALID_SIZE;
    }

    configured_gpio_numbers[*configured_gpio_count] = gpio_number;
    *configured_gpio_count += 1u;

    return ESP_OK;
}

/// @brief Checks driver-specific GPIO, LEDC, timer, channel, and duty-cycle
/// constraints.
/// @param configuration Configuration whose values are checked or copied.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
static esp_err_t kct_motor_driver_validate_configuration(
    const kct_motor_driver_configuration *configuration)
{
    gpio_num_t
        configured_gpio_numbers[KCT_MOTOR_DRIVER_MAXIMUM_CONFIGURED_GPIO_COUNT];
    size_t configured_gpio_count = 0u;
    esp_err_t operation_result;

    if(configuration->driver_model == KCT_MOTOR_DRIVER_TB6612FNG) {
        uint32_t duty_resolution =
            configuration->pwm_timer_configuration.duty_resolution;
        const gpio_num_t tb6612_gpio_numbers[7] = {
            configuration->standby_gpio_number,
            configuration->motor_one_input_one_gpio_number,
            configuration->motor_one_input_two_gpio_number,
            configuration->motor_two_input_one_gpio_number,
            configuration->motor_two_input_two_gpio_number,
            configuration->pwm_channel_one_configuration.gpio_num,
            configuration->pwm_channel_two_configuration.gpio_num
        };

        if(configuration->pwm_timer_configuration.freq_hz == 0u ||
            duty_resolution == 0u || duty_resolution > 20u ||
            configuration->pwm_channel_one_configuration.channel ==
                configuration->pwm_channel_two_configuration.channel ||
            configuration->pwm_channel_one_configuration.speed_mode !=
                configuration->pwm_timer_configuration.speed_mode ||
            configuration->pwm_channel_two_configuration.speed_mode !=
                configuration->pwm_timer_configuration.speed_mode ||
            configuration->pwm_channel_one_configuration.timer_sel !=
                configuration->pwm_timer_configuration.timer_num ||
            configuration->pwm_channel_two_configuration.timer_sel !=
                configuration->pwm_timer_configuration.timer_num) {
            return ESP_ERR_INVALID_ARG;
        }

        for(size_t pin_index = 0u; pin_index < 7u; pin_index++) {
            operation_result = kct_motor_driver_add_unique_gpio(
                tb6612_gpio_numbers[pin_index],
                configured_gpio_numbers,
                &configured_gpio_count);

            if(operation_result != ESP_OK) {
                return operation_result;
            }
        }
    
        if(configuration->pwm_channel_one_configuration.duty >
                ((1ULL << duty_resolution) - 1ULL) ||
            configuration->pwm_channel_two_configuration.duty >
                ((1ULL << duty_resolution) - 1ULL)) {
            return ESP_ERR_INVALID_ARG;
        }

        return ESP_OK;
    }

    if(!kct_motor_driver_gpio_is_valid_or_unassigned(
            configuration->microstep_one_gpio_number) ||
        !kct_motor_driver_gpio_is_valid_or_unassigned(
            configuration->microstep_two_gpio_number) ||
        !kct_motor_driver_gpio_is_valid_or_unassigned(
            configuration->microstep_three_gpio_number)) {
        return ESP_ERR_INVALID_ARG;
    }

    if((configuration->microstep_one_gpio_number >= 0) !=
            (configuration->microstep_two_gpio_number >= 0) ||
        (configuration->microstep_one_gpio_number >= 0) !=
            (configuration->microstep_three_gpio_number >= 0)) {
        return ESP_ERR_INVALID_ARG;
    }

    operation_result = kct_motor_driver_add_unique_gpio(
        configuration->step_gpio_number,
        configured_gpio_numbers,
        &configured_gpio_count);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    operation_result = kct_motor_driver_add_unique_gpio(
        configuration->direction_gpio_number,
        configured_gpio_numbers,
        &configured_gpio_count);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    operation_result = kct_motor_driver_add_unique_gpio(
        configuration->enable_gpio_number,
        configured_gpio_numbers,
        &configured_gpio_count);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    if(configuration->microstep_one_gpio_number >= 0) {
        operation_result = kct_motor_driver_add_unique_gpio(
            configuration->microstep_one_gpio_number,
            configured_gpio_numbers,
            &configured_gpio_count);
        if(operation_result != ESP_OK) {
            return operation_result;
        }

        operation_result = kct_motor_driver_add_unique_gpio(
            configuration->microstep_two_gpio_number,
            configured_gpio_numbers,
            &configured_gpio_count);
        if(operation_result != ESP_OK) {
            return operation_result;
        }

        operation_result = kct_motor_driver_add_unique_gpio(
            configuration->microstep_three_gpio_number,
            configured_gpio_numbers,
            &configured_gpio_count);
        if(operation_result != ESP_OK) {
            return operation_result;
        }
    }

    return ESP_OK;
}

/// @brief Configures an assigned motor-control GPIO as an output.
/// @param gpio_number GPIO number being validated or assigned.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
static esp_err_t kct_motor_driver_configure_output(gpio_num_t gpio_number)
{
    if(gpio_number < 0) {
        return ESP_OK;
    }

    return gpio_set_direction(gpio_number, GPIO_MODE_OUTPUT);
}

/// @brief Calculates the CRC byte used by the TMC2208 UART frame format.
/// @param frame_bytes Eight-byte TMC2208 frame buffer.
/// @param frame_size Number of leading frame bytes included in the CRC
/// calculation.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
static uint8_t kct_motor_driver_calculate_tmc2208_crc(const uint8_t
    *frame_bytes, size_t frame_size)
{
    uint8_t crc_value = 0u;

    for(size_t byte_index = 0u; byte_index < frame_size; byte_index++) {
        uint8_t current_byte = frame_bytes[byte_index];

        for(uint8_t bit_index = 0u; bit_index < 8u; bit_index++) {
            bool mix_value = (((crc_value >> 7u) ^ current_byte) & 0x01u) != 0u;
            crc_value = (crc_value << 1u);
            if(mix_value) {
                crc_value = (crc_value ^ 0x07u);
            }
            current_byte = (current_byte >> 1u);
        }
    }

    return crc_value;
}

/// @brief Configures STEP/DIR/ENABLE and optional microstep pins for a stepper
/// driver.
/// @param motor_driver Caller-owned motor-driver instance.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
static esp_err_t kct_motor_driver_initialize_stepper(kct_motor_driver
    *motor_driver)
{
    const kct_motor_driver_configuration *configuration =
        &motor_driver->configuration;

    if(configuration->step_gpio_number < 0
        || configuration->direction_gpio_number < 0
        || configuration->enable_gpio_number < 0) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t operation_result =
        kct_motor_driver_configure_output(configuration->step_gpio_number);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    operation_result =
        kct_motor_driver_configure_output(configuration->direction_gpio_number);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    operation_result =
        kct_motor_driver_configure_output(configuration->enable_gpio_number);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    operation_result = gpio_set_level(
        configuration->enable_gpio_number,
        configuration->enable_active_high ? 0 : 1);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    operation_result =
        kct_motor_driver_configure_output(
            configuration->microstep_one_gpio_number);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    operation_result =
        kct_motor_driver_configure_output(
            configuration->microstep_two_gpio_number);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    operation_result = kct_motor_driver_configure_output(
        configuration->microstep_three_gpio_number);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    operation_result = gpio_set_level(
        configuration->step_gpio_number,
        configuration->step_active_high ? 0 : 1);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    operation_result = gpio_set_level(
        configuration->direction_gpio_number,
        configuration->direction_inverted ? 1 : 0);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    return gpio_set_level(
        configuration->enable_gpio_number,
        configuration->enable_active_high ? 0 : 1);
}

/// @brief Configures TB6612FNG direction, standby, timer, and PWM channel
/// resources.
/// @param motor_driver Caller-owned motor-driver instance.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
static esp_err_t kct_motor_driver_initialize_tb6612(kct_motor_driver
    *motor_driver)
{
    const kct_motor_driver_configuration *configuration =
        &motor_driver->configuration;

    if(configuration->standby_gpio_number < 0 ||
        configuration->motor_one_input_one_gpio_number < 0 ||
        configuration->motor_one_input_two_gpio_number < 0 ||
        configuration->motor_two_input_one_gpio_number < 0 ||
        configuration->motor_two_input_two_gpio_number < 0 ||
        configuration->pwm_channel_one_configuration.gpio_num < 0 ||
        configuration->pwm_channel_two_configuration.gpio_num < 0 ||
        configuration->pwm_timer_configuration.freq_hz == 0u) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t operation_result =
        kct_motor_driver_configure_output(configuration->standby_gpio_number);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    operation_result = gpio_set_level(configuration->standby_gpio_number, 0);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    operation_result = kct_motor_driver_configure_output(
        configuration->motor_one_input_one_gpio_number);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    operation_result = kct_motor_driver_configure_output(
        configuration->motor_one_input_two_gpio_number);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    operation_result = kct_motor_driver_configure_output(
        configuration->motor_two_input_one_gpio_number);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    operation_result = kct_motor_driver_configure_output(
        configuration->motor_two_input_two_gpio_number);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    operation_result =
        gpio_set_level(configuration->motor_one_input_one_gpio_number, 0);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    operation_result =
        gpio_set_level(configuration->motor_one_input_two_gpio_number, 0);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    operation_result =
        gpio_set_level(configuration->motor_two_input_one_gpio_number, 0);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    operation_result =
        gpio_set_level(configuration->motor_two_input_two_gpio_number, 0);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    operation_result =
        ledc_timer_config(&motor_driver->configuration.pwm_timer_configuration);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    motor_driver->pwm_timer_configured = true;
    operation_result = ledc_channel_config(
        &motor_driver->configuration.pwm_channel_one_configuration);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    motor_driver->pwm_channel_one_configured = true;
    operation_result = ledc_channel_config(
        &motor_driver->configuration.pwm_channel_two_configuration);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    motor_driver->pwm_channel_two_configured = true;

    return ESP_OK;
}

/// @brief Validates the selected driver and acquires its GPIO or LEDC
/// resources.
/// @param motor_driver Caller-owned motor-driver instance.
/// @param configuration Configuration whose values are checked or copied.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
esp_err_t kct_motor_driver_initialize(
    kct_motor_driver *motor_driver,
    const kct_motor_driver_configuration *configuration)
{
    if(motor_driver == NULL || configuration == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if(motor_driver->configuration_captured || motor_driver->initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    if(configuration->driver_model < KCT_MOTOR_DRIVER_DRV8825 ||
        configuration->driver_model > KCT_MOTOR_DRIVER_TMC2208) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t operation_result =
        kct_motor_driver_validate_configuration(configuration);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    memset(motor_driver, 0, sizeof(*motor_driver));
    motor_driver->configuration = *configuration;
    motor_driver->configuration_captured = true;

    if(configuration->driver_model == KCT_MOTOR_DRIVER_TB6612FNG) {
        operation_result = kct_motor_driver_initialize_tb6612(motor_driver);
    } else {
        operation_result = kct_motor_driver_initialize_stepper(motor_driver);
    }

    if(operation_result == ESP_OK) {
        motor_driver->initialized = true;
        return ESP_OK;
    }

    kct_motor_driver_deinitialize(motor_driver);

    return operation_result;
}

/// @brief Stop PWM channels and release non-enable GPIOs, retaining ENABLE/STBY
/// inactive.
/// @param motor_driver Driver object to release; it must be zero-initialised
/// before use.
/// @return The first LEDC or GPIO cleanup error, or ESP_OK.
/// @note If cleanup returns an error, call this function again to retry
/// remaining cleanup.
esp_err_t kct_motor_driver_deinitialize(kct_motor_driver *motor_driver)
{
    if(motor_driver == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    motor_driver->initialized = false;
    if(!motor_driver->configuration_captured) {
        return ESP_OK;
    }

    gpio_num_t gpio_numbers[KCT_MOTOR_DRIVER_MAXIMUM_CONFIGURED_GPIO_COUNT];
    size_t gpio_count = 0u;
    esp_err_t first_error = ESP_OK;
    esp_err_t operation_result;
    if(motor_driver->configuration.driver_model == KCT_MOTOR_DRIVER_TB6612FNG) {
        // Keep STBY driven LOW even after other resources are released.
        operation_result =
            gpio_set_level(motor_driver->configuration.standby_gpio_number, 0);
        if(operation_result != ESP_OK) {
            return operation_result;
        }
        if(motor_driver->pwm_channel_two_configured) {
            const ledc_channel_config_t *channel =
                &motor_driver->configuration.pwm_channel_two_configuration;

            operation_result = ledc_stop(
                channel->speed_mode,
                channel->channel,
                0u);
            if(operation_result == ESP_OK) {
                motor_driver->pwm_channel_two_configured = false;
            } else if(first_error == ESP_OK) {
                first_error = operation_result;
            }
        }
        if(motor_driver->pwm_channel_one_configured) {
            const ledc_channel_config_t *channel =
                &motor_driver->configuration.pwm_channel_one_configuration;

            operation_result = ledc_stop(
                channel->speed_mode,
                channel->channel,
                0u);
            if(operation_result == ESP_OK) {
                motor_driver->pwm_channel_one_configured = false;
            } else if(first_error == ESP_OK) {
                first_error = operation_result;
            }
        }
        gpio_numbers[gpio_count++] =
            motor_driver->configuration.motor_one_input_one_gpio_number;
        gpio_numbers[gpio_count++] =
            motor_driver->configuration.motor_one_input_two_gpio_number;
        gpio_numbers[gpio_count++] =
            motor_driver->configuration.motor_two_input_one_gpio_number;
        gpio_numbers[gpio_count++] =
            motor_driver->configuration.motor_two_input_two_gpio_number;
        gpio_numbers[gpio_count++] =
            motor_driver->configuration.pwm_channel_one_configuration.gpio_num;
        gpio_numbers[gpio_count++] =
            motor_driver->configuration.pwm_channel_two_configuration.gpio_num;
    } else {
        // Keep ENABLE driven inactive after teardown, even if STEP/DIR are
        // released.
        operation_result = gpio_set_level(
            motor_driver->configuration.enable_gpio_number,
            motor_driver->configuration.enable_active_high ? 0 : 1);
        if(operation_result != ESP_OK) {
            return operation_result; // Keep resources captured for a retry.
        }
        operation_result = gpio_set_level(
            motor_driver->configuration.step_gpio_number,
            motor_driver->configuration.step_active_high ? 0 : 1);
        if(operation_result != ESP_OK) {
            return operation_result;
        }
        gpio_numbers[gpio_count++] =
            motor_driver->configuration.step_gpio_number;
        gpio_numbers[gpio_count++] =
            motor_driver->configuration.direction_gpio_number;
        if(motor_driver->configuration.microstep_one_gpio_number >= 0) {
            gpio_numbers[gpio_count++] =
                motor_driver->configuration.microstep_one_gpio_number;
            gpio_numbers[gpio_count++] =
                motor_driver->configuration.microstep_two_gpio_number;
            gpio_numbers[gpio_count++] =
                motor_driver->configuration.microstep_three_gpio_number;
        }
    }

    for(size_t pin_index = 0u; pin_index < gpio_count; pin_index++) {
        operation_result = gpio_reset_pin(gpio_numbers[pin_index]);
        if(operation_result != ESP_OK && first_error == ESP_OK) {
            first_error = operation_result;
        }
    }

    if(first_error == ESP_OK &&
        !motor_driver->pwm_channel_one_configured &&
        !motor_driver->pwm_channel_two_configured) {
        motor_driver->pwm_timer_configured = false;
        motor_driver->configuration_captured = false;
    }

    return first_error;
}

/// @brief Changes the enable or standby state of the selected motor driver.
/// @param motor_driver Caller-owned motor-driver instance.
/// @param enabled Whether the driver output should be enabled.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
esp_err_t kct_motor_driver_set_enabled(kct_motor_driver *motor_driver,
    bool enabled)
{
    if(motor_driver == NULL || !motor_driver->initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    if(motor_driver->configuration.driver_model == KCT_MOTOR_DRIVER_TB6612FNG) {
        return gpio_set_level(motor_driver->configuration.standby_gpio_number,
            enabled ? 1 : 0);
    }

    return gpio_set_level(
        motor_driver->configuration.enable_gpio_number,
        enabled == motor_driver->configuration.enable_active_high ? 1 : 0);
}

/// @brief Sets the direction output for a supported STEP/DIR stepper driver.
/// @param motor_driver Caller-owned motor-driver instance.
/// @param positive_direction Logical direction requested by the caller.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
esp_err_t kct_motor_driver_set_direction(kct_motor_driver *motor_driver,
    bool positive_direction)
{
    if(motor_driver == NULL
        || !motor_driver->initialized
        || motor_driver->configuration.driver_model ==
            KCT_MOTOR_DRIVER_TB6612FNG) {
        return ESP_ERR_INVALID_STATE;
    }

    return gpio_set_level(
        motor_driver->configuration.direction_gpio_number,
        positive_direction != motor_driver->configuration.direction_inverted ?
            1 : 0);
}

/// @brief Generates one STEP pulse for a supported STEP/DIR motor driver.
/// @param motor_driver Caller-owned motor-driver instance.
/// @param step_pulse_high_microseconds STEP pulse active duration in
/// microseconds.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
esp_err_t kct_motor_driver_step(
    kct_motor_driver *motor_driver,
    uint32_t step_pulse_high_microseconds)
{
    if(motor_driver == NULL
        || !motor_driver->initialized
        || motor_driver->configuration.driver_model ==
            KCT_MOTOR_DRIVER_TB6612FNG
        || step_pulse_high_microseconds == 0u) {
        return ESP_ERR_INVALID_ARG;
    }

    bool active_level = motor_driver->configuration.step_active_high;
    {
        esp_err_t operation_result = gpio_set_level(
            motor_driver->configuration.step_gpio_number,
            active_level ? 1 : 0);
        if(operation_result != ESP_OK) {
            return operation_result;
        }
    }
    esp_rom_delay_us(step_pulse_high_microseconds);

    return gpio_set_level(
        motor_driver->configuration.step_gpio_number,
        active_level ? 0 : 1);
}

/// @brief Sets the configured microstep-select GPIO pattern.
/// @param motor_driver Caller-owned motor-driver instance.
/// @param resolution Requested microstep resolution.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
esp_err_t kct_motor_driver_set_microstep(
    kct_motor_driver *motor_driver,
    kct_motor_microstep_resolution resolution)
{
    if(motor_driver == NULL || !motor_driver->initialized ||
        (motor_driver->configuration.driver_model != KCT_MOTOR_DRIVER_A4988 &&
         motor_driver->configuration.driver_model != KCT_MOTOR_DRIVER_DRV8825)
             ||
        resolution < KCT_MOTOR_MICROSTEP_FULL ||
        resolution > KCT_MOTOR_MICROSTEP_THIRTY_SECOND) {
        return ESP_ERR_INVALID_ARG;
    }

    if(motor_driver->configuration.microstep_one_gpio_number < 0 ||
        motor_driver->configuration.microstep_two_gpio_number < 0 ||
        motor_driver->configuration.microstep_three_gpio_number < 0) {
        return ESP_ERR_INVALID_STATE;
    }

    bool first_pin_value = false;
    bool second_pin_value = false;
    bool third_pin_value = false;
    if(motor_driver->configuration.driver_model == KCT_MOTOR_DRIVER_A4988) {
        switch (resolution) {
            case KCT_MOTOR_MICROSTEP_FULL:
                first_pin_value = false;
                second_pin_value = false;
                third_pin_value = false;
                break;
            case KCT_MOTOR_MICROSTEP_HALF:
                first_pin_value = true;
                second_pin_value = false;
                third_pin_value = false;
                break;
            case KCT_MOTOR_MICROSTEP_QUARTER:
                first_pin_value = false;
                second_pin_value = true;
                third_pin_value = false;
                break;
            case KCT_MOTOR_MICROSTEP_EIGHTH:
                first_pin_value = true;
                second_pin_value = true;
                third_pin_value = false;
                break;
            case KCT_MOTOR_MICROSTEP_SIXTEENTH:
                first_pin_value = true;
                second_pin_value = true;
                third_pin_value = true;
                break;
            case KCT_MOTOR_MICROSTEP_THIRTY_SECOND:
                return ESP_ERR_NOT_SUPPORTED;
            default:
                return ESP_ERR_INVALID_ARG;
        }
    } else {
        switch (resolution) {
            case KCT_MOTOR_MICROSTEP_FULL:
                first_pin_value = false;
                second_pin_value = false;
                third_pin_value = false;
                break;
            case KCT_MOTOR_MICROSTEP_HALF:
                first_pin_value = true;
                second_pin_value = false;
                third_pin_value = false;
                break;
            case KCT_MOTOR_MICROSTEP_QUARTER:
                first_pin_value = false;
                second_pin_value = true;
                third_pin_value = false;
                break;
            case KCT_MOTOR_MICROSTEP_EIGHTH:
                first_pin_value = true;
                second_pin_value = true;
                third_pin_value = false;
                break;
            case KCT_MOTOR_MICROSTEP_SIXTEENTH:
                first_pin_value = false;
                second_pin_value = false;
                third_pin_value = true;
                break;
            case KCT_MOTOR_MICROSTEP_THIRTY_SECOND:
                first_pin_value = true;
                second_pin_value = false;
                third_pin_value = true;
                break;
            default:
                return ESP_ERR_INVALID_ARG;
        }
    }

    {
        esp_err_t operation_result = gpio_set_level(
            motor_driver->configuration.microstep_one_gpio_number,
            first_pin_value ? 1 : 0);
        if(operation_result != ESP_OK) {
            return operation_result;
        }
        operation_result = gpio_set_level(
            motor_driver->configuration.microstep_two_gpio_number,
            second_pin_value ? 1 : 0);
        if(operation_result != ESP_OK) {
            return operation_result;
        }
        return gpio_set_level(
            motor_driver->configuration.microstep_three_gpio_number,
            third_pin_value ? 1 : 0);
    }
}

/// @brief Sets the signed speed and direction of one TB6612FNG motor channel.
/// @param motor_driver Caller-owned motor-driver instance.
/// @param motor_number TB6612FNG motor channel, one or two.
/// @param speed_per_thousand Signed speed command from -1000 through +1000.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
esp_err_t kct_motor_driver_set_tb6612_motor_speed(
    kct_motor_driver *motor_driver,
    uint8_t motor_number,
    int16_t speed_per_thousand)
{
    if(motor_driver == NULL || !motor_driver->initialized ||
        motor_driver->configuration.driver_model != KCT_MOTOR_DRIVER_TB6612FNG
            ||
        (motor_number != 1u && motor_number != 2u) ||
        speed_per_thousand < -1000 || speed_per_thousand > 1000) {
        return ESP_ERR_INVALID_ARG;
    }

    const kct_motor_driver_configuration *configuration =
        &motor_driver->configuration;

    gpio_num_t input_one_gpio_number;
    gpio_num_t input_two_gpio_number;
    ledc_channel_t pwm_channel;
    ledc_mode_t speed_mode;
    if(motor_number == 1u) {
        input_one_gpio_number =
            motor_driver->configuration.motor_one_input_one_gpio_number;
        input_two_gpio_number =
            motor_driver->configuration.motor_one_input_two_gpio_number;
        pwm_channel = configuration->pwm_channel_one_configuration.channel;
        speed_mode = configuration->pwm_channel_one_configuration.speed_mode;
    } else {
        input_one_gpio_number =
            motor_driver->configuration.motor_two_input_one_gpio_number;
        input_two_gpio_number =
            motor_driver->configuration.motor_two_input_two_gpio_number;
        pwm_channel = configuration->pwm_channel_two_configuration.channel;
        speed_mode = configuration->pwm_channel_two_configuration.speed_mode;
    }

    uint32_t resolution_bits =
        motor_driver->configuration.pwm_timer_configuration.duty_resolution;
    if(resolution_bits == 0u || resolution_bits > 20u) {
        return ESP_ERR_INVALID_ARG;
    }

    // Break before make on every update, including forward-to-reverse
    // changes.
    // If any PWM/GPIO transition fails, STBY is forced low so stale duty
    // cannot
    // drive either motor unexpectedly. The caller must explicitly re-enable.
    esp_err_t operation_result = ledc_set_duty(speed_mode, pwm_channel, 0u);
    if(operation_result == ESP_OK) {
        operation_result = ledc_update_duty(speed_mode, pwm_channel);
    }

    if(operation_result != ESP_OK) {
        gpio_set_level(motor_driver->configuration.standby_gpio_number, 0);
        return operation_result;
    }

    operation_result = gpio_set_level(input_one_gpio_number, 0);
    if(operation_result == ESP_OK) {
        operation_result = gpio_set_level(input_two_gpio_number, 0);
    }

    if(operation_result == ESP_OK && speed_per_thousand > 0) {
        operation_result = gpio_set_level(input_one_gpio_number, 1);
    } else if(operation_result == ESP_OK && speed_per_thousand < 0) {
        operation_result = gpio_set_level(input_two_gpio_number, 1);
    }

    if(operation_result != ESP_OK) {
        gpio_set_level(motor_driver->configuration.standby_gpio_number, 0);
        return operation_result;
    }

    uint64_t maximum_pwm_duty = (1ULL << resolution_bits) - 1ULL;
    uint32_t requested_magnitude =
        (speed_per_thousand < 0 ? -speed_per_thousand : speed_per_thousand);
    uint32_t pwm_duty = ((maximum_pwm_duty * requested_magnitude) / 1000ULL);
    operation_result = ledc_set_duty(speed_mode, pwm_channel, pwm_duty);
    if(operation_result == ESP_OK) {
        operation_result = ledc_update_duty(speed_mode, pwm_channel);
    }

    if(operation_result != ESP_OK) {
        gpio_set_level(motor_driver->configuration.standby_gpio_number, 0);
        // Best effort: PWM remains at zero from the first successful update.
        // Continue after validating the selected driver state.
        ledc_set_duty(speed_mode, pwm_channel, 0u);
        ledc_update_duty(speed_mode, pwm_channel);
    }

    return operation_result;
}

/// @brief Builds an eight-byte TMC2208 register-write frame including its CRC.
/// @param register_address TMC2208 register address to encode in the UART
/// datagram.
/// @param register_value Register value to encode or decoded output value.
/// @param frame_bytes Eight-byte TMC2208 frame buffer.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
esp_err_t kct_motor_driver_tmc2208_create_write_frame(
    uint8_t register_address,
    uint32_t register_value,
    uint8_t frame_bytes[8])
{
    if(frame_bytes == NULL || register_address > 0x7Fu) {
        return ESP_ERR_INVALID_ARG;
    }

    frame_bytes[0] = 0x05u;
    frame_bytes[1] = 0x00u;
    frame_bytes[2] = (register_address | 0x80u);
    // Keep each UART frame element within the eight-bit range without casts.
    frame_bytes[3] = (register_value >> 24u) & 0xFFu;
    frame_bytes[4] = (register_value >> 16u) & 0xFFu;
    frame_bytes[5] = (register_value >> 8u) & 0xFFu;
    frame_bytes[6] = register_value & 0xFFu;
    frame_bytes[7] = kct_motor_driver_calculate_tmc2208_crc(frame_bytes, 7u);

    return ESP_OK;
}

/// @brief Writes a TMC2208 register frame through the selected ESP-IDF UART
/// port.
/// @param uart_port ESP-IDF UART port connected to the driver.
/// @param register_address TMC2208 register address to encode in the UART
/// datagram.
/// @param register_value Register value to encode or decoded output value.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
esp_err_t kct_motor_driver_tmc2208_write_register(
    uart_port_t uart_port,
    uint8_t register_address,
    uint32_t register_value)
{
    uint8_t frame_bytes[8];
    esp_err_t operation_result = kct_motor_driver_tmc2208_create_write_frame(
        register_address,
        register_value,
        frame_bytes);

    if(operation_result != ESP_OK) {
        return operation_result;
    }

    int bytes_written = uart_write_bytes(uart_port, frame_bytes,
        sizeof(frame_bytes));
    if(bytes_written != sizeof(frame_bytes)) {
        return ESP_FAIL;
    }

    return ESP_OK;
}

/// @brief Validates and decodes an eight-byte TMC2208 register-read response.
/// @param frame_bytes Eight-byte TMC2208 frame buffer.
/// @param expected_register_address Register address expected in the received
/// frame.
/// @param register_value Register value to encode or decoded output value.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
esp_err_t kct_motor_driver_tmc2208_decode_read_frame(
    const uint8_t frame_bytes[8],
    uint8_t expected_register_address,
    uint32_t *register_value)
{

    if(frame_bytes == NULL || register_value == NULL ||
        expected_register_address > 0x7Fu) {
        return ESP_ERR_INVALID_ARG;
    }

    // TMC2208 read replies address the bus master using 0xFF.
    if(frame_bytes[0] != 0x05u || frame_bytes[1] != 0xFFu ||
        frame_bytes[2] != expected_register_address) {
        return ESP_ERR_INVALID_RESPONSE;
    }

    uint8_t calculated_crc =
        kct_motor_driver_calculate_tmc2208_crc(frame_bytes, 7u);
    if(calculated_crc != frame_bytes[7]) {
        return ESP_ERR_INVALID_CRC;
    }

    // Use unsigned intermediates before shifting the register bytes.
    // Integer promotion to signed int would make a high-bit shift undefined.
    const uint32_t most_significant_byte = frame_bytes[3];
    const uint32_t second_byte = frame_bytes[4];
    const uint32_t third_byte = frame_bytes[5];
    const uint32_t least_significant_byte = frame_bytes[6];

    *register_value = (most_significant_byte << 24u) |
                      (second_byte << 16u) |
                      (third_byte << 8u) |
                      least_significant_byte;

    return ESP_OK;
}

/// @brief Supply safe GPIO defaults for a chosen driver without touching
/// hardware.
esp_err_t kct_motor_driver_get_default_configuration(
    kct_motor_driver_model driver_model,
    kct_motor_driver_configuration *configuration)
{
    if(configuration == NULL || driver_model < KCT_MOTOR_DRIVER_DRV8825 ||
        driver_model > KCT_MOTOR_DRIVER_TMC2208) {
        return ESP_ERR_INVALID_ARG;
    }

    memset(configuration, 0, sizeof(*configuration));

    configuration->driver_model = driver_model;
    configuration->step_gpio_number = GPIO_NUM_NC;
    configuration->direction_gpio_number = GPIO_NUM_NC;
    configuration->enable_gpio_number = GPIO_NUM_NC;
    configuration->microstep_one_gpio_number = GPIO_NUM_NC;
    configuration->microstep_two_gpio_number = GPIO_NUM_NC;
    configuration->microstep_three_gpio_number = GPIO_NUM_NC;
    configuration->standby_gpio_number = GPIO_NUM_NC;
    configuration->motor_one_input_one_gpio_number = GPIO_NUM_NC;
    configuration->motor_one_input_two_gpio_number = GPIO_NUM_NC;
    configuration->motor_two_input_one_gpio_number = GPIO_NUM_NC;
    configuration->motor_two_input_two_gpio_number = GPIO_NUM_NC;
    configuration->pwm_channel_one_configuration.gpio_num = GPIO_NUM_NC;
    configuration->pwm_channel_two_configuration.gpio_num = GPIO_NUM_NC;
    configuration->step_active_high = true;
    configuration->enable_active_high = false;

    // PWM defaults are valid for TB6612FNG once all physical pins are assigned.
    configuration->pwm_timer_configuration.speed_mode = LEDC_LOW_SPEED_MODE;
    configuration->pwm_timer_configuration.duty_resolution = LEDC_TIMER_10_BIT;
    configuration->pwm_timer_configuration.timer_num = LEDC_TIMER_0;
    configuration->pwm_timer_configuration.freq_hz = 20000u;
    configuration->pwm_timer_configuration.clk_cfg = LEDC_AUTO_CLK;
    configuration->pwm_channel_one_configuration.speed_mode =
        LEDC_LOW_SPEED_MODE;
    configuration->pwm_channel_one_configuration.channel = LEDC_CHANNEL_0;
    configuration->pwm_channel_one_configuration.timer_sel = LEDC_TIMER_0;
    configuration->pwm_channel_two_configuration.speed_mode =
        LEDC_LOW_SPEED_MODE;
    configuration->pwm_channel_two_configuration.channel = LEDC_CHANNEL_1;
    configuration->pwm_channel_two_configuration.timer_sel = LEDC_TIMER_0;

    return ESP_OK;
}

/// @brief Return the driver's stored configuration for inspection only.
const kct_motor_driver_configuration *kct_motor_driver_get_configuration(
    const kct_motor_driver *motor_driver)
{
    if(motor_driver == NULL || !motor_driver->initialized) {
        return NULL;
    }

    return &motor_driver->configuration;
}

// End of file.
