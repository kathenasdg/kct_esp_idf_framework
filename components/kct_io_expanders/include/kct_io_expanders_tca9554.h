///
/// @file kct_io_expanders_tca9554.h
///
/// @brief Typed TCA9554 output control on a shared I2C master bus.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#include "driver/i2c_master.h"
#include "esp_err.h"

/// @brief Register indices on the eight-bit TCA9554 I/O expander.
typedef enum {
    KCT_IO_EXPANDERS_TCA9554_INPUT_REGISTER = 0,
    KCT_IO_EXPANDERS_TCA9554_OUTPUT_REGISTER = 1,
    KCT_IO_EXPANDERS_TCA9554_POLARITY_REGISTER = 2,
    KCT_IO_EXPANDERS_TCA9554_DIRECTION_REGISTER = 3
} kct_io_expanders_tca9554_register;

/// @brief One caller-owned expander registration and its transaction lock.
/// @details The I2C bus belongs to the application and must outlive this
/// object. Share this *same object* between display and audio clients.
typedef struct kct_io_expanders_tca9554 {
    i2c_master_dev_handle_t device_handle;
    SemaphoreHandle_t transaction_mutex;
    bool initialized;
} kct_io_expanders_tca9554;

/// @brief Attach the expander at its seven-bit I2C address, typically 0x20.
/// @details Does not change the power-on direction or output registers.
esp_err_t kct_io_expanders_tca9554_initialize(
    kct_io_expanders_tca9554 *expander,
    i2c_master_bus_handle_t bus_handle, uint8_t device_address);

/// @brief Configure one numbered expander line (0 through 7) as output.
/// @details Read-modify-write is protected by the object's mutex.
esp_err_t kct_io_expanders_tca9554_set_output(
    kct_io_expanders_tca9554 *expander, uint8_t pin_number);

/// @brief Configure one numbered expander line (0 through 7) as input.
esp_err_t kct_io_expanders_tca9554_set_input(
    kct_io_expanders_tca9554 *expander, uint8_t pin_number);

/// @brief Set one output line without modifying any other line.
/// @details Display and audio must share the same object to serialize changes.
esp_err_t kct_io_expanders_tca9554_set_level(
    kct_io_expanders_tca9554 *expander, uint8_t pin_number, bool high);

/// @brief Release only the registered device and its transaction lock.
/// @details The caller owns the bus and retains responsibility for its removal.
esp_err_t kct_io_expanders_tca9554_deinitialize(
    kct_io_expanders_tca9554 *expander);

/// @brief Drive the Waveshare 4B GT911 address-selection reset sequence.
/// @details EXIO5 resets GT911 and EXIO6 selects address 0x14.
/// The caller must prepare the touch controller before probing it.
esp_err_t kct_io_expanders_tca9554_prepare_waveshare_gt911(
    kct_io_expanders_tca9554 *expander);

// End of file.
