///
/// @file kct_motor_driver.h
///
/// @brief Public motor-driver configuration, control, and TMC2208 frame APIs.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "driver/gpio.h"
#include "driver/ledc.h"
#include "driver/uart.h"
#include "esp_err.h"

#include "kct_motor_driver_model.h"

/// @brief Selects the microstep resolution for a supported stepper driver.
typedef enum {
    KCT_MOTOR_MICROSTEP_FULL = 0, ///< Represents motor microstep full.
    KCT_MOTOR_MICROSTEP_HALF, ///< Represents motor microstep half.
    KCT_MOTOR_MICROSTEP_QUARTER, ///< Represents motor microstep quarter.
    KCT_MOTOR_MICROSTEP_EIGHTH, ///< Represents motor microstep eighth.
    KCT_MOTOR_MICROSTEP_SIXTEENTH, ///< Represents motor microstep sixteenth.
    KCT_MOTOR_MICROSTEP_THIRTY_SECOND
} kct_motor_microstep_resolution;

/// @brief Describes GPIO assignments and LEDC settings required by a
/// motor-driver model.
typedef struct {
    /// @brief Configured driver model value owned by this record.
    kct_motor_driver_model driver_model;
    /// @brief STEP pulse output for the configured stepper driver.
    gpio_num_t step_gpio_number;
    /// @brief DIR output for the configured stepper driver.
    gpio_num_t direction_gpio_number;
    /// @brief Configured enable gpio number value owned by this record.
    gpio_num_t enable_gpio_number;
    /// @brief First microstep selection output, or GPIO_NUM_NC when unused.
    gpio_num_t microstep_one_gpio_number;
    /// @brief Second microstep selection output, or GPIO_NUM_NC when unused.
    gpio_num_t microstep_two_gpio_number;
    /// @brief Third microstep selection output, or GPIO_NUM_NC when unused.
    gpio_num_t microstep_three_gpio_number;
    /// @brief Configured standby gpio number value owned by this record.
    gpio_num_t standby_gpio_number;
    /// @brief Configured motor one input one gpio number value owned by this
    /// record.
    gpio_num_t motor_one_input_one_gpio_number;
    /// @brief Configured motor one input two gpio number value owned by this
    /// record.
    gpio_num_t motor_one_input_two_gpio_number;
    /// @brief Configured motor two input one gpio number value owned by this
    /// record.
    gpio_num_t motor_two_input_one_gpio_number;
    /// @brief Configured motor two input two gpio number value owned by this
    /// record.
    gpio_num_t motor_two_input_two_gpio_number;
    /// @brief Configured pwm timer configuration value owned by this record.
    ledc_timer_config_t pwm_timer_configuration;
    /// @brief Configured pwm channel one configuration value owned by this
    /// record.
    ledc_channel_config_t pwm_channel_one_configuration;
    /// @brief Configured pwm channel two configuration value owned by this
    /// record.
    ledc_channel_config_t pwm_channel_two_configuration;
    /// @brief Configured step active high value owned by this record.
    bool step_active_high;
    /// @brief True when the driver enable state is represented by a high logic
    /// level.
    bool enable_active_high;
    /// @brief True when the electrical direction output must be inverted.
    bool direction_inverted;
} kct_motor_driver_configuration;

/// @brief Tracks motor GPIO and LEDC resources acquired by the driver
/// component.
typedef struct {
    /// @brief Configured configuration value owned by this record.
    kct_motor_driver_configuration configuration;
    /// @brief True only while the component is ready to accept operational API
    /// calls.
    bool initialized;
    /// @brief True while this object retains ownership of configured resources
    /// requiring teardown.
    bool configuration_captured;
    /// @brief True after the LEDC timer configuration has succeeded.
    bool pwm_timer_configured;
    /// @brief True while the first LEDC PWM channel remains active and must be
    /// stopped.
    bool pwm_channel_one_configured;
    /// @brief True while the second LEDC PWM channel remains active and must be
    /// stopped.
    bool pwm_channel_two_configured;
} kct_motor_driver;

/// @brief Initialises a zero-initialised driver object and acquires its
/// configured resources.
/// @param motor_driver Caller-owned motor-driver object; initialise it to
/// all-zero before first use.
/// @param configuration Configuration copied into the component; hardware pin
/// ownership begins during initialisation.
/// @return ESP_OK on success; otherwise an ESP-IDF error code.
esp_err_t kct_motor_driver_initialize(
    kct_motor_driver *motor_driver,
    const kct_motor_driver_configuration *configuration);

/// @brief Disables the motor driver, stops PWM channels, and releases
/// non-enable GPIOs.
/// @note ENABLE (stepper) or STBY (TB6612) remains configured as an actively
/// driven inactive output after successful teardown; it is intentionally
/// not reset to input. The application must ensure external fail-safe pulls
/// on these pins for reset/power-loss conditions, and must not repurpose the
/// pin until the motor supply is safely isolated.
/// @param motor_driver Caller-owned motor-driver object; initialise it to
/// all-zero before first use.
/// @return ESP_OK on success; otherwise an ESP-IDF error code.
esp_err_t kct_motor_driver_deinitialize(kct_motor_driver *motor_driver);

/// @brief Enables or disables the selected motor-driver output stage.
/// @param motor_driver Caller-owned motor-driver object; initialise it to
/// all-zero before first use.
/// @param enabled True to enable the shared motor outputs; false to place them
/// in the disabled state.
/// @return ESP_OK on success; otherwise an ESP-IDF error code.
esp_err_t kct_motor_driver_set_enabled(kct_motor_driver *motor_driver,
    bool enabled);

/// @brief Sets the logical direction output for a STEP/DIR motor driver.
/// @param motor_driver Caller-owned motor-driver object; initialise it to
/// all-zero before first use.
/// @param positive_direction True for the configured positive direction; false
/// for the opposite direction.
/// @return ESP_OK on success; otherwise an ESP-IDF error code.
esp_err_t kct_motor_driver_set_direction(kct_motor_driver *motor_driver,
    bool positive_direction);

/// @brief Generates one STEP pulse using the requested active pulse width.
/// @param motor_driver Caller-owned motor-driver object; initialise it to
/// all-zero before first use.
/// @param step_pulse_high_microseconds Duration of the active STEP pulse in
/// microseconds.
/// @return ESP_OK on success; otherwise an ESP-IDF error code.
esp_err_t kct_motor_driver_step(
    kct_motor_driver *motor_driver,
    uint32_t step_pulse_high_microseconds);

/// @brief Sets the microstep-selection pins to the requested resolution.
/// @param motor_driver Caller-owned motor-driver object; initialise it to
/// all-zero before first use.
/// @param resolution Requested microstep mode; all three microstep pins must be
/// configured to use it.
/// @return ESP_OK on success; otherwise an ESP-IDF error code.
esp_err_t kct_motor_driver_set_microstep(
    kct_motor_driver *motor_driver,
    kct_motor_microstep_resolution resolution);

/// @brief Sets the signed speed and direction of one TB6612FNG motor channel.
/// @param motor_driver Caller-owned motor-driver object; initialise it to
/// all-zero before first use.
/// @param motor_number TB6612FNG motor channel number: one or two.
/// @param speed_per_thousand Signed motor speed command in the range -1000
/// through +1000.
/// @return ESP_OK on success; otherwise an ESP-IDF error code.
esp_err_t kct_motor_driver_set_tb6612_motor_speed(
    kct_motor_driver *motor_driver,
    uint8_t motor_number,
    int16_t speed_per_thousand);

/// @brief Encodes an eight-byte TMC2208 UART register-write frame.
/// @param register_address TMC2208 register address to encode or transmit.
/// @param register_value 32-bit register value to encode or return from a
/// decoded frame.
/// @param frame_bytes Eight-byte TMC2208 UART frame buffer; input/output
/// direction depends on the function.
/// @return ESP_OK on success; otherwise an ESP-IDF error code.
esp_err_t kct_motor_driver_tmc2208_create_write_frame(
    uint8_t register_address,
    uint32_t register_value,
    uint8_t frame_bytes[8]);

/// @brief Sends a register-write frame to a TMC2208 on an
/// application-configured UART.
/// @param uart_port ESP-IDF UART port connected to the TMC2208 single-wire
/// interface.
/// @param register_address TMC2208 register address to encode or transmit.
/// @param register_value 32-bit register value to encode or return from a
/// decoded frame.
/// @return ESP_OK on success; otherwise an ESP-IDF error code.
esp_err_t kct_motor_driver_tmc2208_write_register(
    uart_port_t uart_port,
    uint8_t register_address,
    uint32_t register_value);

/// @brief Validates and decodes an eight-byte TMC2208 UART read frame.
/// @param frame_bytes Eight-byte TMC2208 UART frame buffer; input/output
/// direction depends on the function.
/// @param expected_register_address Register address expected in the received
/// TMC2208 frame.
/// @param register_value 32-bit register value to encode or return from a
/// decoded frame.
/// @return ESP_OK on success; otherwise an ESP-IDF error code.
esp_err_t kct_motor_driver_tmc2208_decode_read_frame(
    const uint8_t frame_bytes[8],
    uint8_t expected_register_address,
    uint32_t *register_value);

/// @brief Prepare safe, unassigned GPIO defaults for a selected driver model.
/// @details Does not initialise hardware. All GPIO pins remain GPIO_NUM_NC
/// until the application explicitly supplies verified connections.
/// @param driver_model Motor driver to configure; one of the supported models.
/// @param configuration Caller-owned configuration to populate.
/// @return ESP_OK for a valid model, or ESP_ERR_INVALID_ARG.
esp_err_t kct_motor_driver_get_default_configuration(
    kct_motor_driver_model driver_model,
    kct_motor_driver_configuration *configuration);

/// @brief Get the active driver's stored configuration without copying it.
/// @param motor_driver Initialised driver object.
/// @return Borrowed read-only configuration, or NULL if not initialised.
const kct_motor_driver_configuration *kct_motor_driver_get_configuration(
    const kct_motor_driver *motor_driver);

// End of file.
