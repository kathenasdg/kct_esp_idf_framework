///
/// @file kct_cnc_shield.c
///
/// @brief Implements configurable CNC shield GPIO setup, four-axis control, and
/// teardown.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <string.h>

#include "esp_rom_sys.h"

#include "kct_cnc_shield.h"

enum {
    KCT_CNC_SHIELD_MAXIMUM_CONFIGURED_GPIO_COUNT = 29
};

/// @brief Checks whether a CNC GPIO is valid or explicitly marked unassigned.
/// @param gpio_number GPIO number being validated or assigned.
/// @return true or false according to the documented predicate.
static bool kct_cnc_shield_gpio_is_valid_or_unassigned(gpio_num_t gpio_number)
{
    return gpio_number == GPIO_NUM_NC || (gpio_number >= 0 &&
        gpio_number < GPIO_NUM_MAX);
}

/// @brief Adds a required GPIO to the validation list while rejecting
/// duplicates.
/// @param gpio_number GPIO number being validated or assigned.
/// @param configured_gpio_numbers Array receiving GPIO numbers already reserved
/// by the configuration.
/// @param configured_gpio_count Current number of entries in the GPIO
/// validation array.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
static esp_err_t kct_cnc_shield_add_unique_gpio(
    gpio_num_t gpio_number,
    gpio_num_t
        configured_gpio_numbers[KCT_CNC_SHIELD_MAXIMUM_CONFIGURED_GPIO_COUNT],
    size_t *configured_gpio_count)
{
    if(gpio_number < 0 || gpio_number >= GPIO_NUM_MAX || configured_gpio_count
        == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    for(size_t gpio_index = 0u; gpio_index < *configured_gpio_count;
        gpio_index++) {
        if(configured_gpio_numbers[gpio_index] == gpio_number) {
            return ESP_ERR_INVALID_ARG;
        }
    }

    if(*configured_gpio_count >= KCT_CNC_SHIELD_MAXIMUM_CONFIGURED_GPIO_COUNT) {
        return ESP_ERR_INVALID_SIZE;
    }

    configured_gpio_numbers[*configured_gpio_count] = gpio_number;
    *configured_gpio_count += 1u;

    return ESP_OK;
}

/// @brief Adds an optional GPIO to the validation list when it is assigned.
/// @param gpio_number GPIO number being validated or assigned.
/// @param configured_gpio_numbers Array receiving GPIO numbers already reserved
/// by the configuration.
/// @param configured_gpio_count Current number of entries in the GPIO
/// validation array.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
static esp_err_t kct_cnc_shield_add_optional_gpio(
    gpio_num_t gpio_number,
    gpio_num_t
        configured_gpio_numbers[KCT_CNC_SHIELD_MAXIMUM_CONFIGURED_GPIO_COUNT],
    size_t *configured_gpio_count)
{
    if(!kct_cnc_shield_gpio_is_valid_or_unassigned(gpio_number)) {
        return ESP_ERR_INVALID_ARG;
    }

    if(gpio_number == GPIO_NUM_NC) {
        return ESP_OK;
    }

    return kct_cnc_shield_add_unique_gpio(
        gpio_number,
        configured_gpio_numbers,
        configured_gpio_count);
}

/// @brief Returns the configuration record for the selected X, Y, Z, or A axis.
/// @param shield Caller-owned CNC shield instance.
/// @param axis Selected CNC axis.
/// @return A read-only pointer to the requested value, or NULL when
/// unavailable.
static const kct_cnc_axis_configuration *kct_cnc_shield_get_axis_configuration(
    const kct_cnc_shield *shield,
    kct_cnc_axis axis)
{
    if(shield == NULL) {
        return NULL;
    }

    switch (axis) {
        case KCT_CNC_AXIS_X:
            return &shield->configuration.x_axis;
        case KCT_CNC_AXIS_Y:
            return &shield->configuration.y_axis;
        case KCT_CNC_AXIS_Z:
            return &shield->configuration.z_axis;
        case KCT_CNC_AXIS_A:
            return &shield->configuration.a_axis;
        default:
            return NULL;
    }
}

/// @brief Configures an assigned CNC signal GPIO as an output.
/// @param gpio_number GPIO number being validated or assigned.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
static esp_err_t kct_cnc_shield_configure_output(gpio_num_t gpio_number)
{
    if(gpio_number < 0) {
        return ESP_OK;
    }

    return gpio_set_direction(gpio_number, GPIO_MODE_OUTPUT);
}

/// @brief Configures an assigned CNC limit-switch GPIO as an input with
/// pull-up.
/// @param gpio_number GPIO number being validated or assigned.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
static esp_err_t kct_cnc_shield_configure_input(gpio_num_t gpio_number)
{
    if(gpio_number < 0) {
        return ESP_OK;
    }

    esp_err_t operation_result = gpio_set_direction(gpio_number,
        GPIO_MODE_INPUT);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    return gpio_set_pull_mode(gpio_number, GPIO_PULLUP_ONLY);
}

/// @brief Checks whether at least one CNC axis is selected for initialisation.
/// @param configuration Configuration whose values are checked or copied.
/// @return true or false according to the documented predicate.
static bool kct_cnc_shield_has_enabled_axis(const kct_cnc_shield_configuration
    *configuration)
{
    return configuration->x_axis.axis_enabled ||
        configuration->y_axis.axis_enabled ||
           configuration->z_axis.axis_enabled ||
               configuration->a_axis.axis_enabled;
}

/// @brief Validates required STEP/DIR and all-or-none microstep GPIO
/// assignments for one axis.
/// @param axis_configuration Configuration for the selected CNC axis.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
static esp_err_t kct_cnc_shield_validate_axis(const kct_cnc_axis_configuration
    *axis_configuration)
{
    if(!axis_configuration->axis_enabled) {
        return ESP_OK;
    }

    if(axis_configuration->step_gpio_number < 0 ||
        axis_configuration->step_gpio_number >= GPIO_NUM_MAX ||
        axis_configuration->direction_gpio_number < 0 ||
        axis_configuration->direction_gpio_number >= GPIO_NUM_MAX) {
        return ESP_ERR_INVALID_ARG;
    }

    bool first_microstep_pin_is_configured =
        axis_configuration->microstep_one_gpio_number >= 0;
    bool second_microstep_pin_is_configured =
        axis_configuration->microstep_two_gpio_number >= 0;
    bool third_microstep_pin_is_configured =
        axis_configuration->microstep_three_gpio_number >= 0;
    if(first_microstep_pin_is_configured != second_microstep_pin_is_configured
        ||
        first_microstep_pin_is_configured != third_microstep_pin_is_configured)
            {
        return ESP_ERR_INVALID_ARG;
    }

    if(!kct_cnc_shield_gpio_is_valid_or_unassigned(
        axis_configuration->microstep_one_gpio_number) ||
        !kct_cnc_shield_gpio_is_valid_or_unassigned(
            axis_configuration->microstep_two_gpio_number) ||
        !kct_cnc_shield_gpio_is_valid_or_unassigned(
            axis_configuration->microstep_three_gpio_number) ||
        !kct_cnc_shield_gpio_is_valid_or_unassigned(
            axis_configuration->minimum_limit_gpio_number) ||
        !kct_cnc_shield_gpio_is_valid_or_unassigned(
            axis_configuration->maximum_limit_gpio_number)) {
        return ESP_ERR_INVALID_ARG;
    }

    return ESP_OK;
}

/// @brief Validates uniqueness and range for the shared enable and all
/// enabled-axis GPIOs.
/// @param configuration Configuration whose values are checked or copied.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
static esp_err_t kct_cnc_shield_validate_gpio_assignments(
    const kct_cnc_shield_configuration *configuration)
{
    gpio_num_t
        configured_gpio_numbers[KCT_CNC_SHIELD_MAXIMUM_CONFIGURED_GPIO_COUNT];
    size_t configured_gpio_count = 0u;
    esp_err_t operation_result = kct_cnc_shield_add_unique_gpio(
        configuration->shared_enable_gpio_number,
        configured_gpio_numbers,
        &configured_gpio_count);

    if(operation_result != ESP_OK) {
        return operation_result;
    }

    const kct_cnc_axis_configuration *axis_configurations[4];
    axis_configurations[0] = &configuration->x_axis;
    axis_configurations[1] = &configuration->y_axis;
    axis_configurations[2] = &configuration->z_axis;
    axis_configurations[3] = &configuration->a_axis;

    for(size_t axis_index = 0u; axis_index < 4u; axis_index++) {
        const kct_cnc_axis_configuration *axis_configuration =
            axis_configurations[axis_index];
        gpio_num_t axis_gpio_numbers[7];

        if(!axis_configuration->axis_enabled) {
            continue;
        }

        axis_gpio_numbers[0] = axis_configuration->step_gpio_number;
        axis_gpio_numbers[1] = axis_configuration->direction_gpio_number;
        axis_gpio_numbers[2] = axis_configuration->microstep_one_gpio_number;
        axis_gpio_numbers[3] = axis_configuration->microstep_two_gpio_number;
        axis_gpio_numbers[4] = axis_configuration->microstep_three_gpio_number;
        axis_gpio_numbers[5] = axis_configuration->minimum_limit_gpio_number;
        axis_gpio_numbers[6] = axis_configuration->maximum_limit_gpio_number;

        for(size_t pin_index = 0u; pin_index < 7u; pin_index++) {
            operation_result = kct_cnc_shield_add_optional_gpio(
                axis_gpio_numbers[pin_index],
                configured_gpio_numbers,
                &configured_gpio_count);

            if(operation_result != ESP_OK) {
                return operation_result;
            }
        }
    }

    return ESP_OK;
}

/// @brief Configures STEP, DIR, microstep, and optional limit GPIOs for one
/// enabled axis.
/// @param axis_configuration Configuration for the selected CNC axis.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
static esp_err_t kct_cnc_shield_configure_axis(const kct_cnc_axis_configuration
    *axis_configuration)
{
    if(!axis_configuration->axis_enabled) {
        return ESP_OK;
    }

    esp_err_t operation_result =
        kct_cnc_shield_configure_output(axis_configuration->step_gpio_number);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    operation_result =
        kct_cnc_shield_configure_output(
            axis_configuration->direction_gpio_number);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    operation_result = kct_cnc_shield_configure_output(
        axis_configuration->microstep_one_gpio_number);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    operation_result = kct_cnc_shield_configure_output(
        axis_configuration->microstep_two_gpio_number);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    operation_result = kct_cnc_shield_configure_output(
        axis_configuration->microstep_three_gpio_number);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    operation_result = kct_cnc_shield_configure_input(
        axis_configuration->minimum_limit_gpio_number);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    operation_result =
        kct_cnc_shield_configure_input(
            axis_configuration->maximum_limit_gpio_number);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    operation_result = gpio_set_level(axis_configuration->step_gpio_number, 0);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    operation_result =
        gpio_set_level(axis_configuration->direction_gpio_number, 0);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    if(axis_configuration->microstep_one_gpio_number >= 0) {
        operation_result =
            gpio_set_level(axis_configuration->microstep_one_gpio_number, 0);
        if(operation_result != ESP_OK) {
            return operation_result;
        }

        operation_result =
            gpio_set_level(axis_configuration->microstep_two_gpio_number, 0);
        if(operation_result != ESP_OK) {
            return operation_result;
        }

        operation_result =
            gpio_set_level(axis_configuration->microstep_three_gpio_number, 0);
        if(operation_result != ESP_OK) {
            return operation_result;
        }
    }

    return ESP_OK;
}

/// @brief Validates the selected axes and configures the shared CNC shield GPIO
/// resources.
/// @param shield Caller-owned CNC shield instance.
/// @param configuration Configuration whose values are checked or copied.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
esp_err_t kct_cnc_shield_initialize(
    kct_cnc_shield *shield,
    const kct_cnc_shield_configuration *configuration)
{
    if(shield == NULL || configuration == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if(shield->configuration_captured || shield->initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    if(configuration->shared_enable_gpio_number < 0 ||
        configuration->step_pulse_high_microseconds == 0u) {
        return ESP_ERR_INVALID_ARG;
    }

    if((configuration->shield_model != KCT_CNC_SHIELD_CNC_V3 &&
         configuration->shield_model != KCT_CNC_SHIELD_KEYESTUDIO_CNC_V3) ||
        (configuration->motor_driver_model != KCT_MOTOR_DRIVER_A4988 &&
         configuration->motor_driver_model != KCT_MOTOR_DRIVER_DRV8825)) {
        return ESP_ERR_INVALID_ARG;
    }

    if(!kct_cnc_shield_has_enabled_axis(configuration)) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t operation_result =
        kct_cnc_shield_validate_axis(&configuration->x_axis);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    operation_result = kct_cnc_shield_validate_axis(&configuration->y_axis);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    operation_result = kct_cnc_shield_validate_axis(&configuration->z_axis);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    operation_result = kct_cnc_shield_validate_axis(&configuration->a_axis);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    operation_result = kct_cnc_shield_validate_gpio_assignments(configuration);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    memset(shield, 0, sizeof(*shield));
    shield->configuration = *configuration;
    shield->configuration_captured = true;

    operation_result = gpio_set_direction(
        configuration->shared_enable_gpio_number,
        GPIO_MODE_OUTPUT);
    if(operation_result != ESP_OK) {
        kct_cnc_shield_deinitialize(shield);
        return operation_result;
    }

    operation_result = gpio_set_level(
        configuration->shared_enable_gpio_number,
        configuration->enable_active_high ? 0 : 1);
    if(operation_result != ESP_OK) {
        kct_cnc_shield_deinitialize(shield);
        return operation_result;
    }

    operation_result = kct_cnc_shield_configure_axis(&configuration->x_axis);
    if(operation_result == ESP_OK) {
        operation_result =
            kct_cnc_shield_configure_axis(&configuration->y_axis);
    }

    if(operation_result == ESP_OK) {
        operation_result =
            kct_cnc_shield_configure_axis(&configuration->z_axis);
    }

    if(operation_result == ESP_OK) {
        operation_result =
            kct_cnc_shield_configure_axis(&configuration->a_axis);
    }

    if(operation_result != ESP_OK) {
        kct_cnc_shield_deinitialize(shield);
        return operation_result;
    }

    shield->initialized = true;

    return ESP_OK;
}

/// @brief Deinitialise a CNC shield; retain the shared ENABLE GPIO as a driven
/// inactive output.
/// @param shield Shield object to release; it must have been zero-initialised
/// before use.
/// @return The first GPIO operation error, or ESP_OK.
esp_err_t kct_cnc_shield_deinitialize(kct_cnc_shield *shield)
{
    if(shield == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    shield->initialized = false;
    if(!shield->configuration_captured) {
        return ESP_OK;
    }

    // Fail closed: leave ENABLE driven inactive throughout and after teardown.
    // Never reset this pin to an uncontrolled input state.
    esp_err_t operation_result = gpio_set_level(
        shield->configuration.shared_enable_gpio_number,
        shield->configuration.enable_active_high ? 0 : 1);
    if(operation_result != ESP_OK) {
        return operation_result; // Retain ownership so cleanup can be retried.
    }

    const kct_cnc_axis_configuration *axis_configurations[4];
    gpio_num_t gpio_numbers[KCT_CNC_SHIELD_MAXIMUM_CONFIGURED_GPIO_COUNT];
    size_t gpio_count = 0u;
    size_t pin_index;
    axis_configurations[0] = &shield->configuration.x_axis;
    axis_configurations[1] = &shield->configuration.y_axis;
    axis_configurations[2] = &shield->configuration.z_axis;
    axis_configurations[3] = &shield->configuration.a_axis;

    for(size_t axis_index = 0u; axis_index < 4u; axis_index++) {
        const kct_cnc_axis_configuration *axis_configuration =
            axis_configurations[axis_index];
        gpio_num_t axis_gpio_numbers[7];

        if(!axis_configuration->axis_enabled) {
            continue;
        }

        axis_gpio_numbers[0] = axis_configuration->step_gpio_number;
        axis_gpio_numbers[1] = axis_configuration->direction_gpio_number;
        axis_gpio_numbers[2] = axis_configuration->microstep_one_gpio_number;
        axis_gpio_numbers[3] = axis_configuration->microstep_two_gpio_number;
        axis_gpio_numbers[4] = axis_configuration->microstep_three_gpio_number;
        axis_gpio_numbers[5] = axis_configuration->minimum_limit_gpio_number;
        axis_gpio_numbers[6] = axis_configuration->maximum_limit_gpio_number;

        for(pin_index = 0u; pin_index < 7u; pin_index++) {
            if(axis_gpio_numbers[pin_index] >= 0) {
                gpio_numbers[gpio_count++] = axis_gpio_numbers[pin_index];
            }
        }
    }

    esp_err_t first_error = ESP_OK;
    for(pin_index = 0u; pin_index < gpio_count; pin_index++) {
        operation_result = gpio_reset_pin(gpio_numbers[pin_index]);
        if(operation_result != ESP_OK && first_error == ESP_OK) {
            first_error = operation_result;
        }
    }

    if(first_error == ESP_OK) {
        shield->configuration_captured = false;
    }

    return first_error;
}

/// @brief Enables or disables the shared stepper-driver enable line.
/// @param shield Caller-owned CNC shield instance.
/// @param enabled Whether the driver output should be enabled.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
esp_err_t kct_cnc_shield_set_motors_enabled(kct_cnc_shield *shield,
    bool enabled)
{
    if(shield == NULL || !shield->initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    return gpio_set_level(
        shield->configuration.shared_enable_gpio_number,
        enabled == shield->configuration.enable_active_high ? 1 : 0);
}

/// @brief Sets the logical direction output for one enabled CNC axis.
/// @param shield Caller-owned CNC shield instance.
/// @param axis Selected CNC axis.
/// @param positive_direction Logical direction requested by the caller.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
esp_err_t kct_cnc_shield_set_axis_direction(
    kct_cnc_shield *shield,
    kct_cnc_axis axis,
    bool positive_direction)
{
    const kct_cnc_axis_configuration *axis_configuration =
        kct_cnc_shield_get_axis_configuration(
        shield,
        axis);

    if(shield == NULL || !shield->initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    if(axis_configuration == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if(!axis_configuration->axis_enabled ||
        axis_configuration->direction_gpio_number < 0) {
        return ESP_ERR_INVALID_STATE;
    }

    return gpio_set_level(
        axis_configuration->direction_gpio_number,
        positive_direction != axis_configuration->direction_inverted ? 1 : 0);
}

/// @brief Generates one STEP pulse for an enabled CNC axis.
/// @param shield Caller-owned CNC shield instance.
/// @param axis Selected CNC axis.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
esp_err_t kct_cnc_shield_pulse_axis(kct_cnc_shield *shield, kct_cnc_axis axis)
{
    const kct_cnc_axis_configuration *axis_configuration =
        kct_cnc_shield_get_axis_configuration(
        shield,
        axis);

    if(shield == NULL || !shield->initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    if(axis_configuration == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if(!axis_configuration->axis_enabled ||
        axis_configuration->step_gpio_number < 0) {
        return ESP_ERR_INVALID_STATE;
    }

    esp_err_t operation_result =
        gpio_set_level(axis_configuration->step_gpio_number, 1);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    esp_rom_delay_us(shield->configuration.step_pulse_high_microseconds);

    return gpio_set_level(axis_configuration->step_gpio_number, 0);
}

/// @brief Sets the three microstep-selection outputs for an enabled axis.
/// @param shield Caller-owned CNC shield instance.
/// @param axis Selected CNC axis.
/// @param resolution Requested microstep resolution.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
esp_err_t kct_cnc_shield_set_axis_microstep(
    kct_cnc_shield *shield,
    kct_cnc_axis axis,
    kct_cnc_microstep_resolution resolution)
{
    if(shield == NULL || !shield->initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    const kct_cnc_axis_configuration *axis_configuration =
        kct_cnc_shield_get_axis_configuration(
        shield, axis);
    if(axis_configuration == NULL ||
        resolution < KCT_CNC_MICROSTEP_FULL ||
        resolution > KCT_CNC_MICROSTEP_THIRTY_SECOND) {
        return ESP_ERR_INVALID_ARG;
    }

    if(!axis_configuration->axis_enabled) {
        return ESP_ERR_INVALID_STATE;
    }

    if(axis_configuration->microstep_one_gpio_number < 0
        || axis_configuration->microstep_two_gpio_number < 0
        || axis_configuration->microstep_three_gpio_number < 0) {
        return ESP_ERR_INVALID_STATE;
    }

    bool first_pin_value = false;
    bool second_pin_value = false;
    bool third_pin_value = false;
    if(shield->configuration.motor_driver_model == KCT_MOTOR_DRIVER_A4988) {
        switch (resolution) {
            case KCT_CNC_MICROSTEP_FULL:
                first_pin_value = false;
                second_pin_value = false;
                third_pin_value = false;
                break;
            case KCT_CNC_MICROSTEP_HALF:
                first_pin_value = true;
                second_pin_value = false;
                third_pin_value = false;
                break;
            case KCT_CNC_MICROSTEP_QUARTER:
                first_pin_value = false;
                second_pin_value = true;
                third_pin_value = false;
                break;
            case KCT_CNC_MICROSTEP_EIGHTH:
                first_pin_value = true;
                second_pin_value = true;
                third_pin_value = false;
                break;
            case KCT_CNC_MICROSTEP_SIXTEENTH:
                first_pin_value = true;
                second_pin_value = true;
                third_pin_value = true;
                break;
            case KCT_CNC_MICROSTEP_THIRTY_SECOND:
                return ESP_ERR_NOT_SUPPORTED;
            default:
                return ESP_ERR_INVALID_ARG;
        }
    } else {
        switch (resolution) {
            case KCT_CNC_MICROSTEP_FULL:
                first_pin_value = false;
                second_pin_value = false;
                third_pin_value = false;
                break;
            case KCT_CNC_MICROSTEP_HALF:
                first_pin_value = true;
                second_pin_value = false;
                third_pin_value = false;
                break;
            case KCT_CNC_MICROSTEP_QUARTER:
                first_pin_value = false;
                second_pin_value = true;
                third_pin_value = false;
                break;
            case KCT_CNC_MICROSTEP_EIGHTH:
                first_pin_value = true;
                second_pin_value = true;
                third_pin_value = false;
                break;
            case KCT_CNC_MICROSTEP_SIXTEENTH:
                first_pin_value = false;
                second_pin_value = false;
                third_pin_value = true;
                break;
            case KCT_CNC_MICROSTEP_THIRTY_SECOND:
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
            axis_configuration->microstep_one_gpio_number,
            first_pin_value ? 1 : 0);
        if(operation_result != ESP_OK) {
            return operation_result;
        }

        operation_result = gpio_set_level(
            axis_configuration->microstep_two_gpio_number,
            second_pin_value ? 1 : 0);
        if(operation_result != ESP_OK) {
            return operation_result;
        }

        return gpio_set_level(
            axis_configuration->microstep_three_gpio_number,
            third_pin_value ? 1 : 0);
    }
}

/// @brief Reads one configured minimum or maximum limit-switch input.
/// @param shield Caller-owned CNC shield instance.
/// @param axis Selected CNC axis.
/// @param read_minimum_limit True to read the minimum limit input; false to
/// read the maximum input.
/// @param limit_is_active Output reporting whether the requested limit input is
/// active.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
static esp_err_t kct_cnc_shield_read_limit(kct_cnc_shield *shield,
    kct_cnc_axis axis,
    bool read_minimum_limit, bool *limit_is_active)
{
    if(shield == NULL || !shield->initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    const kct_cnc_axis_configuration *axis_configuration =
        kct_cnc_shield_get_axis_configuration(
        shield, axis);
    if(axis_configuration == NULL || limit_is_active == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if(!axis_configuration->axis_enabled) {
        return ESP_ERR_INVALID_STATE;
    }

    gpio_num_t limit_gpio_number =
        read_minimum_limit ? axis_configuration->minimum_limit_gpio_number
        : axis_configuration->maximum_limit_gpio_number;
    if(limit_gpio_number < 0) {
        return ESP_ERR_INVALID_STATE;
    }

    int limit_level = gpio_get_level(limit_gpio_number);
    if(limit_level < 0) {
        return ESP_FAIL;
    }

    *limit_is_active = axis_configuration->limit_switch_active_low ?
        limit_level == 0
        : limit_level != 0;

    return ESP_OK;
}

/// @brief Reads the configured minimum-travel switch for an enabled axis.
/// @param shield Caller-owned CNC shield instance.
/// @param axis Selected CNC axis.
/// @param limit_is_active Output reporting whether the requested limit input is
/// active.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
esp_err_t kct_cnc_shield_read_minimum_limit(
    kct_cnc_shield *shield,
    kct_cnc_axis axis,
    bool *limit_is_active)
{
    return kct_cnc_shield_read_limit(shield, axis, true, limit_is_active);
}

/// @brief Reads the configured maximum-travel switch for an enabled axis.
/// @param shield Caller-owned CNC shield instance.
/// @param axis Selected CNC axis.
/// @param limit_is_active Output reporting whether the requested limit input is
/// active.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
esp_err_t kct_cnc_shield_read_maximum_limit(
    kct_cnc_shield *shield,
    kct_cnc_axis axis,
    bool *limit_is_active)
{
    /// @brief Reads a selected minimum or maximum limit switch and applies
    /// active-level polarity.
    /// @return ESP_OK on success or an ESP-IDF error code on failure.
    return kct_cnc_shield_read_limit(shield, axis, false, limit_is_active);
}

/// @brief Initialise a configuration template without enabling a motor output.
esp_err_t kct_cnc_shield_get_default_configuration(
    kct_cnc_shield_model shield_model,
    kct_motor_driver_model motor_driver_model,
    kct_cnc_shield_configuration *configuration)
{
    if(configuration == NULL ||
        (shield_model != KCT_CNC_SHIELD_CNC_V3 &&
         shield_model != KCT_CNC_SHIELD_KEYESTUDIO_CNC_V3) ||
        (motor_driver_model != KCT_MOTOR_DRIVER_A4988 &&
         motor_driver_model != KCT_MOTOR_DRIVER_DRV8825)) {
        return ESP_ERR_INVALID_ARG;
    }

    memset(configuration, 0, sizeof(*configuration));

    configuration->shield_model = shield_model;
    configuration->motor_driver_model = motor_driver_model;
    configuration->shared_enable_gpio_number = GPIO_NUM_NC;
    configuration->step_pulse_high_microseconds = 5u;

    kct_cnc_axis_configuration *axes[4] = {
        &configuration->x_axis,
        &configuration->y_axis,
        &configuration->z_axis,
        &configuration->a_axis
    };

    for(size_t axis_index = 0u; axis_index < 4u; axis_index++) {
        axes[axis_index]->step_gpio_number = GPIO_NUM_NC;
        axes[axis_index]->direction_gpio_number = GPIO_NUM_NC;
        axes[axis_index]->microstep_one_gpio_number = GPIO_NUM_NC;
        axes[axis_index]->microstep_two_gpio_number = GPIO_NUM_NC;
        axes[axis_index]->microstep_three_gpio_number = GPIO_NUM_NC;
        axes[axis_index]->minimum_limit_gpio_number = GPIO_NUM_NC;
        axes[axis_index]->maximum_limit_gpio_number = GPIO_NUM_NC;
        axes[axis_index]->limit_switch_active_low = true;
    }

    return ESP_OK;
}

/// @brief Return the shield's active configuration by borrowed read-only
/// reference.
const kct_cnc_shield_configuration *kct_cnc_shield_get_configuration(
    const kct_cnc_shield *shield)
{
    if(shield == NULL || !shield->initialized) {
        return NULL;
    }

    return &shield->configuration;
}

// End of file.
