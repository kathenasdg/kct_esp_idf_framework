///
/// @file kct_touch_controllers_profile.c
///
/// @brief Manages one YAML-configured touch controller and its private I2C bus.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include "kct_device_configuration.h"
#include "kct_touch_controllers.h"
#include "kct_io_expanders_tca9554.h"

/// @brief Prepare a built-in controller only when its YAML declares a reset
/// GPIO.
/// @param configuration Complete, validated touch configuration from the
/// selected YAML.
/// @return ESP_OK if the reset sequence succeeded or was not required.
static esp_err_t kct_touch_controllers_profile_prepare(
    const kct_touch_controllers_build_configuration *configuration)
{
    if(configuration->controller == KCT_TOUCH_CONTROLLERS_CONTROLLER_GT911) {
        if(configuration->reset_gpio_number == GPIO_NUM_NC ||
            configuration->interrupt_gpio_number == GPIO_NUM_NC) {
            return ESP_ERR_NOT_SUPPORTED;
        }

        return kct_touch_controllers_gt911_prepare(
            configuration->reset_gpio_number,
            configuration->interrupt_gpio_number,
            configuration->i2c_address);
    }

    if(configuration->reset_gpio_number == GPIO_NUM_NC) {
        return ESP_OK;
    }

    if(configuration->controller == KCT_TOUCH_CONTROLLERS_CONTROLLER_FT6336U) {
        return
            kct_touch_controllers_ft6336u_prepare(
                configuration->reset_gpio_number);
    }

    if(configuration->controller == KCT_TOUCH_CONTROLLERS_CONTROLLER_CST816S) {
        return
            kct_touch_controllers_cst816s_prepare(
                configuration->reset_gpio_number);
    }

    if(configuration->controller == KCT_TOUCH_CONTROLLERS_CONTROLLER_CST9220) {
        return
            kct_touch_controllers_cst9220_prepare(
                configuration->reset_gpio_number);
    }

    return ESP_ERR_NOT_SUPPORTED;
}

/// @brief Complete profile setup using a borrowed or newly created bus.
static esp_err_t kct_touch_controllers_profile_finish_initialize(
    kct_touch_controllers_profile_device *profile_device,
    const kct_touch_controllers_build_configuration *configuration)
{
    esp_err_t operation_result = ESP_OK;

    // Probe exactly the address selected by YAML, rather than silently
    // accepting a different controller at another address on the bus.
    uint8_t detected_address = 0u;

    operation_result = kct_touch_controllers_probe_build_configured(
        profile_device->bus_handle,
        &detected_address);

    if(operation_result == ESP_OK && detected_address !=
        configuration->i2c_address) {
        operation_result = ESP_ERR_NOT_FOUND;
    }

    if(operation_result == ESP_OK) {
        operation_result =
            kct_touch_controllers_add_build_configured_i2c_device(
            profile_device->bus_handle,
            &profile_device->device_handle);
    }

    if(operation_result == ESP_OK) {
        operation_result = kct_touch_controllers_initialize_from_build_config(
            &profile_device->touch_device,
            profile_device->device_handle);
    }

    if(operation_result != ESP_OK) {
        // Retain any failed cleanup ownership in profile_device so the caller
        // can retry profile_deinitialize() instead of leaking the bus.
        kct_touch_controllers_profile_deinitialize(profile_device);
    }

    return operation_result;
}

/// @brief Initialise the YAML-selected profile on its configured I2C port.
esp_err_t kct_touch_controllers_profile_initialize(
    kct_touch_controllers_profile_device *profile_device)
{
    if(profile_device == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if(profile_device->bus_handle != NULL ||
        profile_device->device_handle != NULL ||
        profile_device->touch_device.initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    kct_touch_controllers_build_configuration configuration = {0};
    esp_err_t result = kct_touch_controllers_get_build_configuration(
        &configuration);
    if(result != ESP_OK) {
        return result;
    }

    if(configuration.controller == KCT_TOUCH_CONTROLLERS_CONTROLLER_GENERIC) {
        return ESP_ERR_NOT_SUPPORTED;
    }

    result = kct_touch_controllers_profile_prepare(&configuration);
    if(result != ESP_OK) {
        return result;
    }

    i2c_master_bus_config_t bus_configuration = {0};
    bus_configuration.i2c_port = configuration.i2c_port;
    bus_configuration.sda_io_num = configuration.i2c_data_gpio_number;
    bus_configuration.scl_io_num = configuration.i2c_clock_gpio_number;
    bus_configuration.clk_source = I2C_CLK_SRC_DEFAULT;
    bus_configuration.glitch_ignore_cnt = 7u;
    bus_configuration.flags.enable_internal_pullup = true;

    result = i2c_new_master_bus(&bus_configuration,
        &profile_device->bus_handle);
    if(result != ESP_OK) {
        return result;
    }

    profile_device->bus_owned = true;
    return kct_touch_controllers_profile_finish_initialize(
        profile_device, &configuration);
}

/// @brief Borrow a caller-owned bus without deleting it during teardown.
esp_err_t kct_touch_controllers_profile_initialize_with_bus(
    kct_touch_controllers_profile_device *profile_device,
    i2c_master_bus_handle_t bus_handle)
{
    if(profile_device == NULL || bus_handle == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if(profile_device->bus_handle != NULL ||
        profile_device->device_handle != NULL ||
        profile_device->touch_device.initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    kct_touch_controllers_build_configuration configuration = {0};
    esp_err_t result = kct_touch_controllers_get_build_configuration(
        &configuration);
    if(result != ESP_OK) {
        return result;
    }

    if(configuration.controller == KCT_TOUCH_CONTROLLERS_CONTROLLER_GENERIC) {
        return ESP_ERR_NOT_SUPPORTED;
    }

    result = kct_touch_controllers_profile_prepare(&configuration);
    if(result != ESP_OK) {
        return result;
    }

    profile_device->bus_handle = bus_handle;
    profile_device->bus_owned = false;
    return kct_touch_controllers_profile_finish_initialize(
        profile_device, &configuration);
}

/// @brief Initialise the Waveshare GT911 using the shared TCA9554.
/// @details Unlike the direct-GPIO profile API, this method resets the
/// touch panel through expander lines 5 and 6, then borrows the I2C bus.
esp_err_t kct_touch_controllers_profile_initialize_with_expander(
    kct_touch_controllers_profile_device *profile_device,
    i2c_master_bus_handle_t bus_handle,
    kct_io_expanders_tca9554 *expander)
{
    if(profile_device == NULL || bus_handle == NULL || expander == NULL ||
        !expander->initialized) {
        return ESP_ERR_INVALID_ARG;
    }

    if(profile_device->bus_handle != NULL ||
        profile_device->device_handle != NULL ||
        profile_device->touch_device.initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    const kct_device_configuration_profile *profile =
        kct_device_configuration_get_display_controller_boards_build_profile();
    if(profile == NULL || profile->device_model !=
        KCT_DEVICE_CONFIGURATION_MODEL_WAVESHARE_ESP32_S3_TOUCH_LCD_4B ||
        profile->touch_i2c_address != 0x14u) {
        return ESP_ERR_NOT_SUPPORTED;
    }

    kct_touch_controllers_build_configuration configuration = {0};
    esp_err_t result = kct_touch_controllers_get_build_configuration(
        &configuration);
    if(result != ESP_OK) {
        return result;
    }

    if(configuration.controller != KCT_TOUCH_CONTROLLERS_CONTROLLER_GT911 ||
        configuration.reset_gpio_number != GPIO_NUM_NC ||
        configuration.interrupt_gpio_number != GPIO_NUM_NC) {
        return ESP_ERR_NOT_SUPPORTED;
    }

    result = kct_io_expanders_tca9554_prepare_waveshare_gt911(expander);
    if(result != ESP_OK) {
        return result;
    }

    profile_device->bus_handle = bus_handle;
    profile_device->bus_owned = false;

    return kct_touch_controllers_profile_finish_initialize(
        profile_device, &configuration);
}

/// @brief Release owned touch resources in reverse initialisation order.
esp_err_t kct_touch_controllers_profile_deinitialize(
    kct_touch_controllers_profile_device *profile_device)
{
    if(profile_device == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t operation_result = kct_touch_controllers_deinitialize(
        &profile_device->touch_device);

    if(operation_result != ESP_OK) {
        return operation_result;
    }

    if(profile_device->device_handle != NULL) {
        operation_result = kct_touch_controllers_remove_i2c_device(
            &profile_device->device_handle);

        if(operation_result != ESP_OK) {
            return operation_result;
        }
    }

    if(profile_device->bus_owned && profile_device->bus_handle != NULL) {
        operation_result = i2c_del_master_bus(profile_device->bus_handle);

        if(operation_result != ESP_OK) {
            return operation_result;
        }

        profile_device->bus_handle = NULL;
        profile_device->bus_owned = false;
    }

    if(!profile_device->bus_owned) {
        profile_device->bus_handle = NULL;
    }

    return ESP_OK;
}

/// @brief Forward contact reads without duplicating the controller's decoding
/// logic.
esp_err_t kct_touch_controllers_profile_get_points(
    kct_touch_controllers_profile_device *profile_device,
    kct_touch_controllers_point *touch_points,
    size_t touch_point_capacity,
    size_t *touch_point_count)
{
    if(profile_device == NULL || !profile_device->touch_device.initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    return kct_touch_controllers_read_points(
        &profile_device->touch_device,
        touch_points,
        touch_point_capacity,
        touch_point_count);
}

// End of file.
