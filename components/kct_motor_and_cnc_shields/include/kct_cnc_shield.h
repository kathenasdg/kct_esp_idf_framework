///
/// @file kct_cnc_shield.h
///
/// @brief Public four-axis CNC shield configuration and motion-control APIs.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "driver/gpio.h"
#include "esp_err.h"

#include "kct_motor_driver_model.h"

/// @brief Identifies the supported CNC Shield V3 hardware variants.
typedef enum {
    KCT_CNC_SHIELD_CNC_V3 = 0, ///< Represents cnc shield cnc v3.
    KCT_CNC_SHIELD_KEYESTUDIO_CNC_V3
} kct_cnc_shield_model;

/// @brief Selects one independently configurable X, Y, Z, or A motion axis.
typedef enum {
    KCT_CNC_AXIS_X = 0, ///< Represents cnc axis x.
    KCT_CNC_AXIS_Y, ///< Represents cnc axis y.
    KCT_CNC_AXIS_Z, ///< Represents cnc axis z.
    KCT_CNC_AXIS_A
} kct_cnc_axis;

/// @brief Selects the microstep resolution represented by three driver pins.
typedef enum {
    KCT_CNC_MICROSTEP_FULL = 0, ///< Represents cnc microstep full.
    KCT_CNC_MICROSTEP_HALF, ///< Represents cnc microstep half.
    KCT_CNC_MICROSTEP_QUARTER, ///< Represents cnc microstep quarter.
    KCT_CNC_MICROSTEP_EIGHTH, ///< Represents cnc microstep eighth.
    KCT_CNC_MICROSTEP_SIXTEENTH, ///< Represents cnc microstep sixteenth.
    KCT_CNC_MICROSTEP_THIRTY_SECOND
} kct_cnc_microstep_resolution;

/// @brief Configures one physical CNC axis. Disable unused axes; at least one
/// axis must be enabled.
typedef struct {
    /// @brief STEP pulse output for the configured stepper driver.
    gpio_num_t step_gpio_number;
    /// @brief DIR output for the configured stepper driver.
    gpio_num_t direction_gpio_number;
    /// @brief First microstep selection output, or GPIO_NUM_NC when unused.
    gpio_num_t microstep_one_gpio_number;
    /// @brief Second microstep selection output, or GPIO_NUM_NC when unused.
    gpio_num_t microstep_two_gpio_number;
    /// @brief Third microstep selection output, or GPIO_NUM_NC when unused.
    gpio_num_t microstep_three_gpio_number;
    /// @brief Optional minimum-travel limit-switch input.
    gpio_num_t minimum_limit_gpio_number;
    /// @brief Optional maximum-travel limit-switch input.
    gpio_num_t maximum_limit_gpio_number;
    /// @brief Set true only for a physical CNC axis that the application
    /// intends to initialise.
    bool axis_enabled;
    /// @brief True when the electrical direction output must be inverted.
    bool direction_inverted;
    /// @brief True when a low logic level indicates an active limit switch.
    bool limit_switch_active_low;
} kct_cnc_axis_configuration;

/// @brief Stores the shared enable signal, driver model, pulse timing, and four
/// optional axis records.
typedef struct {
    /// @brief Configured shield model value owned by this record.
    kct_cnc_shield_model shield_model;
    /// @brief Configured motor driver model value owned by this record.
    kct_motor_driver_model motor_driver_model;
    /// @brief Enable output shared by the installed CNC stepper drivers.
    gpio_num_t shared_enable_gpio_number;
    /// @brief Active STEP pulse width in microseconds.
    uint32_t step_pulse_high_microseconds;
    /// @brief Independent X-axis configuration; it can be disabled.
    kct_cnc_axis_configuration x_axis;
    /// @brief Independent Y-axis configuration; it can be disabled.
    kct_cnc_axis_configuration y_axis;
    /// @brief Independent Z-axis configuration; it can be disabled.
    kct_cnc_axis_configuration z_axis;
    /// @brief Independent A-axis configuration; it can be disabled or
    /// electrically cloned by shield jumpers.
    kct_cnc_axis_configuration a_axis;
    /// @brief True when the driver enable state is represented by a high logic
    /// level.
    bool enable_active_high;
} kct_cnc_shield_configuration;

/// @brief Tracks CNC GPIO configuration ownership and initialisation state.
typedef struct {
    /// @brief Configured configuration value owned by this record.
    kct_cnc_shield_configuration configuration;
    /// @brief True only while the component is ready to accept operational API
    /// calls.
    bool initialized;
    /// @brief True while this object retains ownership of configured resources
    /// requiring teardown.
    bool configuration_captured;
} kct_cnc_shield;

/// @brief Validates and initialises the selected CNC Shield V3 axes and shared
/// enable signal.
/// @param shield Caller-owned CNC shield object; initialise it to all-zero
/// before first use.
/// @param configuration Configuration copied into the component; hardware pin
/// ownership begins during initialisation.
/// @return ESP_OK on success; otherwise an ESP-IDF error code.
esp_err_t kct_cnc_shield_initialize(
    kct_cnc_shield *shield,
    const kct_cnc_shield_configuration *configuration);

/// @brief Disables shared driver enable and releases non-enable CNC GPIOs.
/// @note The shared ENABLE pin remains actively driven inactive after teardown.
/// Provide an external fail-safe pull for reset/power loss; do not repurpose
///       the pin while motor power is present.
/// @param shield Caller-owned CNC shield object; initialise it to all-zero
/// before first use.
/// @return ESP_OK on success; otherwise an ESP-IDF error code.
esp_err_t kct_cnc_shield_deinitialize(kct_cnc_shield *shield);

/// @brief Enables or disables all stepper drivers connected to the shared
/// enable line.
/// @param shield Caller-owned CNC shield object; initialise it to all-zero
/// before first use.
/// @param enabled True to enable the shared motor outputs; false to place them
/// in the disabled state.
/// @return ESP_OK on success; otherwise an ESP-IDF error code.
esp_err_t kct_cnc_shield_set_motors_enabled(kct_cnc_shield *shield,
    bool enabled);

/// @brief Sets direction for one enabled X, Y, Z, or A axis.
/// @param shield Caller-owned CNC shield object; initialise it to all-zero
/// before first use.
/// @param axis One of the independently configurable X, Y, Z, or A axes.
/// @param positive_direction True for the configured positive direction; false
/// for the opposite direction.
/// @return ESP_OK on success; otherwise an ESP-IDF error code.
esp_err_t kct_cnc_shield_set_axis_direction(
    kct_cnc_shield *shield,
    kct_cnc_axis axis,
    bool positive_direction);

/// @brief Generates one configured STEP pulse on one enabled axis.
/// @param shield Caller-owned CNC shield object; initialise it to all-zero
/// before first use.
/// @param axis One of the independently configurable X, Y, Z, or A axes.
/// @return ESP_OK on success; otherwise an ESP-IDF error code.
esp_err_t kct_cnc_shield_pulse_axis(kct_cnc_shield *shield, kct_cnc_axis axis);

/// @brief Selects the configured microstep resolution for one enabled axis.
/// @param shield Caller-owned CNC shield object; initialise it to all-zero
/// before first use.
/// @param axis One of the independently configurable X, Y, Z, or A axes.
/// @param resolution Requested microstep mode; all three microstep pins must be
/// configured to use it.
/// @return ESP_OK on success; otherwise an ESP-IDF error code.
esp_err_t kct_cnc_shield_set_axis_microstep(
    kct_cnc_shield *shield,
    kct_cnc_axis axis,
    kct_cnc_microstep_resolution resolution);

/// @brief Reads the minimum-travel limit switch assigned to one axis.
/// @param shield Caller-owned CNC shield object; initialise it to all-zero
/// before first use.
/// @param axis One of the independently configurable X, Y, Z, or A axes.
/// @param limit_is_active Output set to true when the selected limit input is
/// electrically active.
/// @return ESP_OK on success; otherwise an ESP-IDF error code.
esp_err_t kct_cnc_shield_read_minimum_limit(
    kct_cnc_shield *shield,
    kct_cnc_axis axis,
    bool *limit_is_active);

/// @brief Reads the maximum-travel limit switch assigned to one axis.
/// @param shield Caller-owned CNC shield object; initialise it to all-zero
/// before first use.
/// @param axis One of the independently configurable X, Y, Z, or A axes.
/// @param limit_is_active Output set to true when the selected limit input is
/// electrically active.
/// @return ESP_OK on success; otherwise an ESP-IDF error code.
esp_err_t kct_cnc_shield_read_maximum_limit(
    kct_cnc_shield *shield,
    kct_cnc_axis axis,
    bool *limit_is_active);

/// @brief Prepare safe, unassigned GPIO defaults for a CNC shield.
/// @details All axes are disabled and no GPIO is assigned. The application must
///          supply verified pins and explicitly enable at least one axis.
/// @param shield_model Supported CNC shield model.
/// @param motor_driver_model Supported STEP/DIR model (A4988 or DRV8825).
/// @param configuration Caller-owned output configuration.
/// @return ESP_OK for supported models, or ESP_ERR_INVALID_ARG.
esp_err_t kct_cnc_shield_get_default_configuration(
    kct_cnc_shield_model shield_model,
    kct_motor_driver_model motor_driver_model,
    kct_cnc_shield_configuration *configuration);

/// @brief Read the active CNC configuration without allocating or copying data.
/// @param shield Initialised CNC shield.
/// @return Borrowed read-only configuration, or NULL if not initialised.
const kct_cnc_shield_configuration *kct_cnc_shield_get_configuration(
    const kct_cnc_shield *shield);

// End of file.
