///
/// @file kct_io_expanders_tca9554.c
///
/// @brief TCA9554 register access with serialized output changes.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include "kct_io_expanders_tca9554.h"
#include "freertos/task.h"

/// @brief Read one eight-bit register without changing any output.
static esp_err_t kct_io_expanders_tca9554_read_register(
    kct_io_expanders_tca9554 *expander, uint8_t register_number,
    uint8_t *register_value)
{
    return i2c_master_transmit_receive(expander->device_handle,
        &register_number, 1u, register_value, 1u, 1000);
}

/// @brief Replace one register; callers serialize read-modify-write.
static esp_err_t kct_io_expanders_tca9554_write_register(
    kct_io_expanders_tca9554 *expander, uint8_t register_number,
    uint8_t register_value)
{
    const uint8_t message[] = {register_number, register_value};

    return i2c_master_transmit(expander->device_handle, message,
        sizeof(message), 1000);
}

/// @brief Read, change and write one bit under the shared expander lock.
static esp_err_t kct_io_expanders_tca9554_change_bit(
    kct_io_expanders_tca9554 *expander, uint8_t register_number,
    uint8_t pin_number, bool high)
{
    if(expander == NULL || !expander->initialized || pin_number > 7u) {
        return ESP_ERR_INVALID_ARG;
    }

    if(xSemaphoreTakeRecursive(expander->transaction_mutex,
        portMAX_DELAY) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }

    uint8_t register_value = 0u;
    esp_err_t result = kct_io_expanders_tca9554_read_register(
        expander, register_number, &register_value);
    if(result == ESP_OK) {
        const uint8_t pin_mask = (uint8_t)(1u << pin_number);
        register_value = high ? (uint8_t)(register_value | pin_mask) :
            (uint8_t)(register_value & (uint8_t)~pin_mask);
        result = kct_io_expanders_tca9554_write_register(expander,
            register_number, register_value);
    }

    xSemaphoreGiveRecursive(expander->transaction_mutex);

    return result;
}

/// @brief Attach one I2C slave without claiming ownership of the bus.
esp_err_t kct_io_expanders_tca9554_initialize(
    kct_io_expanders_tca9554 *expander,
    i2c_master_bus_handle_t bus_handle, uint8_t device_address)
{
    if(expander == NULL || bus_handle == NULL || device_address > 0x7Fu) {
        return ESP_ERR_INVALID_ARG;
    }

    if(expander->initialized || expander->device_handle != NULL ||
        expander->transaction_mutex != NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    expander->transaction_mutex = xSemaphoreCreateRecursiveMutex();
    if(expander->transaction_mutex == NULL) {
        return ESP_ERR_NO_MEM;
    }

    const i2c_device_config_t device_configuration = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = device_address,
        .scl_speed_hz = 100000u
    };

    esp_err_t result = i2c_master_bus_add_device(bus_handle,
        &device_configuration, &expander->device_handle);
    if(result != ESP_OK) {
        vSemaphoreDelete(expander->transaction_mutex);
        expander->transaction_mutex = NULL;
        return result;
    }

    expander->initialized = true;

    return ESP_OK;
}

/// @brief Clear the corresponding direction bit to enable an output.
esp_err_t kct_io_expanders_tca9554_set_output(
    kct_io_expanders_tca9554 *expander, uint8_t pin_number)
{
    return kct_io_expanders_tca9554_change_bit(expander,
        KCT_IO_EXPANDERS_TCA9554_DIRECTION_REGISTER, pin_number, false);
}

/// @brief Set the corresponding direction bit to release an input.
esp_err_t kct_io_expanders_tca9554_set_input(
    kct_io_expanders_tca9554 *expander, uint8_t pin_number)
{
    return kct_io_expanders_tca9554_change_bit(expander,
        KCT_IO_EXPANDERS_TCA9554_DIRECTION_REGISTER, pin_number, true);
}

/// @brief Change only the selected output bit, preserving other clients.
esp_err_t kct_io_expanders_tca9554_set_level(
    kct_io_expanders_tca9554 *expander, uint8_t pin_number, bool high)
{
    return kct_io_expanders_tca9554_change_bit(expander,
        KCT_IO_EXPANDERS_TCA9554_OUTPUT_REGISTER, pin_number, high);
}

/// @brief Release the device registration but leave the I2C bus untouched.
esp_err_t kct_io_expanders_tca9554_deinitialize(
    kct_io_expanders_tca9554 *expander)
{
    if(expander == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if(expander->device_handle != NULL) {
        esp_err_t result = i2c_master_bus_rm_device(expander->device_handle);
        if(result != ESP_OK) {
            return result;
        }
        expander->device_handle = NULL;
    }

    if(expander->transaction_mutex != NULL) {
        vSemaphoreDelete(expander->transaction_mutex);
        expander->transaction_mutex = NULL;
    }

    expander->initialized = false;

    return ESP_OK;
}

/// @brief Reset the GT911 while setting its I2C address to 0x14.
/// @details Follow Waveshare's EXIO6/EXIO5 sequence. Each individual
/// expander update preserves unrelated LCD and amplifier lines.
esp_err_t kct_io_expanders_tca9554_prepare_waveshare_gt911(
    kct_io_expanders_tca9554 *expander)
{
    if(expander == NULL || !expander->initialized) {
        return ESP_ERR_INVALID_ARG;
    }

    // Bias reset high while enabling the output, avoiding an extra pulse.
    esp_err_t result = kct_io_expanders_tca9554_set_level(expander,
        5u, true);
    if(result == ESP_OK) {
        result = kct_io_expanders_tca9554_set_output(expander, 5u);
    }

    if(result == ESP_OK) {
        result = kct_io_expanders_tca9554_set_level(expander, 6u, false);
    }

    if(result == ESP_OK) {
        result = kct_io_expanders_tca9554_set_output(expander, 6u);
    }

    if(result != ESP_OK) {
        return result;
    }

    // Hold address-select low, pulse reset, then release the interrupt line.
    vTaskDelay(pdMS_TO_TICKS(200u));
    result = kct_io_expanders_tca9554_set_level(expander, 5u, false);
    if(result != ESP_OK) {
        return result;
    }

    vTaskDelay(pdMS_TO_TICKS(200u));
    result = kct_io_expanders_tca9554_set_level(expander, 5u, true);
    if(result != ESP_OK) {
        return result;
    }

    vTaskDelay(pdMS_TO_TICKS(200u));
    // Release EXIO6 after address selection, as the board BSP requires.
    result = kct_io_expanders_tca9554_set_input(expander, 6u);

    return result;
}

// End of file.
