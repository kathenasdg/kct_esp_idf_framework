///
/// @file kct_touch_controllers.c
///
/// @brief Implements GT911, FT6336U, CST816S, CST9220 and generic I2C touch
/// adapters.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "kct_touch_controllers.h"
#include "kct_device_configuration_display_controllers.h"

/// @brief Reads one or more controller registers using the correct address
/// width.
/// @param touch_device Caller-owned touch-device instance.
/// @param register_address GT911 16-bit touch-controller register address.
/// @param read_buffer Caller-owned destination buffer for bytes read from the
/// controller.
/// @param read_size Number of bytes to read into the destination buffer.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
static esp_err_t kct_touch_controllers_read_registers(
    kct_touch_controllers_device *touch_device,
    uint16_t register_address,
    uint8_t *read_buffer,
    size_t read_size)
{
    if(touch_device == NULL || read_buffer == NULL || read_size == 0u) {
        return ESP_ERR_INVALID_ARG;
    }

    const uint8_t register_bytes[2] = {
        (register_address >> 8u), register_address
    };

    return i2c_master_transmit_receive(
        touch_device->device_handle,
        register_bytes,
        2u,
        read_buffer,
        read_size,
        100);
}

/// @brief Read one-byte-addressed FT6336U or CST816S controller registers.
static esp_err_t kct_touch_controllers_read_one_byte_register(
    kct_touch_controllers_device *touch_device, uint8_t register_address,
    uint8_t *read_buffer, size_t read_size)
{
    if(touch_device == NULL || read_buffer == NULL || read_size == 0u) {
        return ESP_ERR_INVALID_ARG;
    }

    return i2c_master_transmit_receive(touch_device->device_handle,
        &register_address, 1u, read_buffer, read_size, 100);
}

/// @brief Send a CST9220 two-byte command (no data byte).
static esp_err_t
    kct_touch_controllers_cst9220_command(kct_touch_controllers_device
        *touch_device, uint16_t command)
{
    const uint8_t command_bytes[2] = {
        (command >> 8u), command
    };

    return i2c_master_transmit(touch_device->device_handle, command_bytes,
        sizeof(command_bytes), 100);
}

/// @brief Identify CST9220 project firmware and enter the appropriate reporting
/// mode.
/// @details Firmware project 0x542F is legacy and does not use a report ACK;
/// other project IDs use D101 report mode and ACK each successful read.
/// Initialization is deferred until I2C reporting/identification is requested.
static esp_err_t
    kct_touch_controllers_cst9220_initialize_protocol(
        kct_touch_controllers_device *touch_device)
{
    if(touch_device->cst9220_protocol_initialized) {
        return ESP_OK;
    }

    esp_err_t operation_result =
        kct_touch_controllers_cst9220_command(touch_device, 0xD101u);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    // Allow the controller's command/report page to settle before reading
    // D204.
    vTaskDelay(pdMS_TO_TICKS(10u));

    uint8_t identity[4] = {0};
    operation_result = kct_touch_controllers_read_registers(touch_device,
        0xD204u, identity, sizeof(identity));
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    const uint16_t chip_identifier =
        (identity[2] | (identity[3] << 8u));
    if(chip_identifier != 0x9220u) {
        return ESP_ERR_NOT_SUPPORTED;
    }

    const uint16_t project_identifier =
        (identity[0] | (identity[1] << 8u));
    const bool legacy_protocol = (project_identifier == 0x542Fu);
    if(legacy_protocol) {
        operation_result = kct_touch_controllers_cst9220_command(touch_device,
            0xD109u);
        if(operation_result != ESP_OK) {
            return operation_result;
        }

        // Legacy firmware needs the same mode-transition settling interval.
        vTaskDelay(pdMS_TO_TICKS(10u));
    }

    touch_device->cst9220_project_identifier = project_identifier;
    touch_device->cst9220_legacy_protocol = legacy_protocol;
    touch_device->cst9220_protocol_initialized = true;

    return ESP_OK;
}

/// @brief Writes one controller register using the correct address width.
/// @param touch_device Caller-owned touch-device instance.
/// @param register_address GT911 16-bit touch-controller register address.
/// @param register_value Single register byte to write to the touch controller.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
static esp_err_t kct_touch_controllers_write_register(
    kct_touch_controllers_device *touch_device,
    uint16_t register_address,
    uint8_t register_value)
{
    if(touch_device == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    const uint8_t register_bytes[3] = {
        (register_address >> 8u), register_address, register_value
    };

    return i2c_master_transmit(touch_device->device_handle, register_bytes,
                               sizeof(register_bytes), 100);
}

/// @brief Clamps a controller coordinate to the configured screen dimensions.
/// @param coordinate Raw coordinate returned by the touch controller.
/// @param maximum_coordinate Screen dimension used as an exclusive upper bound.
/// @return The coordinate clipped to the final valid screen pixel.
static uint16_t kct_touch_controllers_limit_coordinate(uint16_t coordinate,
    uint16_t maximum_coordinate)
{
    if(coordinate >= maximum_coordinate) {
        return (maximum_coordinate - 1u);
    }

    return coordinate;
}

/// @brief Probes the supported I2C address candidates for the selected touch
/// controller.
/// @param bus_handle Caller-owned I2C bus handle.
/// @param controller Touch-controller model whose I2C address candidates are
/// probed.
/// @param detected_touch_i2c_address Output receiving the detected seven-bit
/// I2C address.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
esp_err_t kct_touch_controllers_probe(
    i2c_master_bus_handle_t bus_handle,
    kct_touch_controllers_controller controller,
    uint8_t *detected_touch_i2c_address)
{
    if(bus_handle == NULL || detected_touch_i2c_address == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if(controller == KCT_TOUCH_CONTROLLERS_CONTROLLER_GT911) {
        esp_err_t probe_result = i2c_master_probe(bus_handle, 0x5Du, 100);
        if(probe_result == ESP_OK) {
            *detected_touch_i2c_address = 0x5Du;
            return ESP_OK;
        }

        probe_result = i2c_master_probe(bus_handle, 0x14u, 100);
        if(probe_result == ESP_OK) {
            *detected_touch_i2c_address = 0x14u;
            return ESP_OK;
        }

        return probe_result;
    }

    if(controller == KCT_TOUCH_CONTROLLERS_CONTROLLER_FT6336U ||
       controller == KCT_TOUCH_CONTROLLERS_CONTROLLER_CST816S ||
       controller == KCT_TOUCH_CONTROLLERS_CONTROLLER_CST9220) {
        const uint8_t address = controller ==
            KCT_TOUCH_CONTROLLERS_CONTROLLER_FT6336U ? 0x38u :
            (controller == KCT_TOUCH_CONTROLLERS_CONTROLLER_CST816S ? 0x15u :
                0x5Au);
        const esp_err_t probe_result = i2c_master_probe(bus_handle, address,
            100);
        if(probe_result == ESP_OK) {
            *detected_touch_i2c_address = address;
        }

        return probe_result;
    }

    // Generic adapters have no universal I2C address: use a profile-specific
    // probe or call i2c_master_probe with the adapter's configured address.
    if(controller == KCT_TOUCH_CONTROLLERS_CONTROLLER_GENERIC) {
        return ESP_ERR_NOT_SUPPORTED;
    }

    return ESP_ERR_INVALID_ARG;
}

/// @brief Registers a touch peripheral on the caller-owned I2C master bus.
/// @param bus_handle Caller-owned I2C bus handle.
/// @param device_address Seven-bit I2C address assigned to the touch
/// peripheral.
/// @param clock_frequency_hertz Bus clock for this device registration, in
/// hertz.
/// @param device_handle Output receiving the registered device handle; caller
/// owns and removes the registration.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
esp_err_t kct_touch_controllers_add_i2c_device(
    i2c_master_bus_handle_t bus_handle,
    uint8_t device_address,
    uint32_t clock_frequency_hertz,
    i2c_master_dev_handle_t *device_handle)
{
    if(bus_handle == NULL
        || device_handle == NULL
        || device_address > 0x7Fu
        || clock_frequency_hertz == 0u) {
        return ESP_ERR_INVALID_ARG;
    }

    *device_handle = NULL;
    i2c_device_config_t device_configuration = {0};
    device_configuration.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    device_configuration.device_address = device_address;
    device_configuration.scl_speed_hz = clock_frequency_hertz;

    return i2c_master_bus_add_device(bus_handle, &device_configuration,
        device_handle);
}

/// @brief Removes a registered touch peripheral and clears its handle on
/// success.
/// @param device_handle Output receiving the registered device handle; caller
/// owns and removes the registration.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
esp_err_t kct_touch_controllers_remove_i2c_device(i2c_master_dev_handle_t
    *device_handle)
{
    if(device_handle == NULL || *device_handle == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t operation_result = i2c_master_bus_rm_device(*device_handle);
    if(operation_result == ESP_OK) {
        *device_handle = NULL;
    }

    return operation_result;
}

/// @brief Resolves the touch-controller model named by a shared device profile.
/// @param profile Immutable generated device profile.
/// @param controller Output receiving the supported touch-controller model.
/// @return ESP_OK when the profile names GT911 or a generic controller.
static esp_err_t kct_touch_controllers_profile_controller(
    const kct_device_configuration_profile *profile,
    kct_touch_controllers_controller *controller)
{
    if(profile == NULL || controller == NULL || profile->touch_controller_name
        == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if(profile->touch_selection ==
        KCT_DEVICE_CONFIGURATION_TOUCH_SELECTION_GT911 ||
        (profile->touch_selection ==
            KCT_DEVICE_CONFIGURATION_TOUCH_SELECTION_AUTOMATIC &&
         strcmp(profile->touch_controller_name, "GT911") == 0)) {
        *controller = KCT_TOUCH_CONTROLLERS_CONTROLLER_GT911;
        return ESP_OK;
    }

    if((profile->touch_selection ==
        KCT_DEVICE_CONFIGURATION_TOUCH_SELECTION_FT6336U ||
         profile->touch_selection ==
             KCT_DEVICE_CONFIGURATION_TOUCH_SELECTION_AUTOMATIC) &&
        strcmp(profile->touch_controller_name, "FT6336U") == 0) {
        *controller = KCT_TOUCH_CONTROLLERS_CONTROLLER_FT6336U;
        return ESP_OK;
    }

    if((profile->touch_selection ==
        KCT_DEVICE_CONFIGURATION_TOUCH_SELECTION_CST816S ||
        profile->touch_selection ==
            KCT_DEVICE_CONFIGURATION_TOUCH_SELECTION_AUTOMATIC) &&
        strcmp(profile->touch_controller_name, "CST816S") == 0) {
        *controller = KCT_TOUCH_CONTROLLERS_CONTROLLER_CST816S;
        return ESP_OK;
    }

    if((profile->touch_selection ==
        KCT_DEVICE_CONFIGURATION_TOUCH_SELECTION_CST9220 ||
        profile->touch_selection ==
            KCT_DEVICE_CONFIGURATION_TOUCH_SELECTION_AUTOMATIC) &&
        strcmp(profile->touch_controller_name, "CST9220") == 0) {
        *controller = KCT_TOUCH_CONTROLLERS_CONTROLLER_CST9220;
        return ESP_OK;
    }

    if(profile->touch_selection ==
        KCT_DEVICE_CONFIGURATION_TOUCH_SELECTION_GENERIC &&
        strcmp(profile->touch_controller_name, "GENERIC") == 0) {
        *controller = KCT_TOUCH_CONTROLLERS_CONTROLLER_GENERIC;
        return ESP_OK;
    }

    return ESP_ERR_NOT_SUPPORTED;
}

/// @brief Reads and validates the touch portion of the selected build-time
/// device profile.
/// @param configuration Output receiving controller, wiring, address, clock and
/// screen geometry.
/// @return ESP_OK when the profile contains supported touch runtime data;
/// otherwise an ESP-IDF error code.
esp_err_t
    kct_touch_controllers_get_build_configuration(
        kct_touch_controllers_build_configuration *configuration)
{
    const kct_device_configuration_profile *profile =
        kct_device_configuration_get_display_controller_boards_build_profile();
    kct_touch_controllers_controller controller;

    if(configuration == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    memset(configuration, 0, sizeof(*configuration));

    if(profile == NULL || !profile->touch_runtime_supported ||
        profile->touch_interface == NULL || strcmp(profile->touch_interface,
            "I2C") != 0 ||
        profile->touch_i2c_address < 0 ||
        profile->touch_i2c_data_gpio_number < 0 ||
            profile->touch_i2c_data_gpio_number > 63 ||
        profile->touch_i2c_clock_gpio_number < 0 ||
            profile->touch_i2c_clock_gpio_number > 63 ||
        profile->touch_i2c_clock_frequency_hertz == 0u ||
        profile->panel_width_pixels == 0u || profile->panel_height_pixels ==
            0u) {
        return ESP_ERR_NOT_SUPPORTED;
    }

    esp_err_t operation_result =
        kct_touch_controllers_profile_controller(profile, &controller);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    if((controller == KCT_TOUCH_CONTROLLERS_CONTROLLER_FT6336U &&
        profile->touch_i2c_address != 0x38) ||
       (controller == KCT_TOUCH_CONTROLLERS_CONTROLLER_CST816S &&
           profile->touch_i2c_address != 0x15) ||
       (controller == KCT_TOUCH_CONTROLLERS_CONTROLLER_CST9220 &&
           profile->touch_i2c_address != 0x5A)) {
        return ESP_ERR_NOT_SUPPORTED;
    }

    configuration->controller = controller;
    configuration->i2c_data_gpio_number = profile->touch_i2c_data_gpio_number;
    configuration->i2c_clock_gpio_number = profile->touch_i2c_clock_gpio_number;
    configuration->reset_gpio_number = profile->touch_reset_gpio_number;
    configuration->interrupt_gpio_number = profile->touch_interrupt_gpio_number;
    configuration->i2c_address = profile->touch_i2c_address;
    configuration->i2c_port = profile->touch_i2c_port == 1u ?
        I2C_NUM_1 : I2C_NUM_0;
    configuration->i2c_clock_frequency_hertz =
        profile->touch_i2c_clock_frequency_hertz;
    configuration->screen_width_pixels = profile->panel_width_pixels;
    configuration->screen_height_pixels = profile->panel_height_pixels;

    return ESP_OK;
}

/// @brief Probes the exact I2C address assigned by the selected device profile.
/// @param bus_handle Caller-owned I2C master bus handle.
/// @param detected_touch_i2c_address Output receiving the profile address when
/// the device responds.
/// @return ESP_OK on success or an ESP-IDF error code.
esp_err_t kct_touch_controllers_probe_build_configured(
    i2c_master_bus_handle_t bus_handle,
    uint8_t *detected_touch_i2c_address)
{
    kct_touch_controllers_build_configuration configuration;

    if(bus_handle == NULL || detected_touch_i2c_address == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t operation_result =
        kct_touch_controllers_get_build_configuration(&configuration);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    operation_result = i2c_master_probe(bus_handle, configuration.i2c_address,
        100);
    if(operation_result == ESP_OK) {
        *detected_touch_i2c_address = configuration.i2c_address;
    }

    return operation_result;
}

/// @brief Registers the touch device using the selected profile address and I2C
/// clock.
/// @param bus_handle Caller-owned I2C bus handle.
/// @param device_handle Output receiving the registered device handle.
/// @return ESP_OK on success or an ESP-IDF error code.
esp_err_t kct_touch_controllers_add_build_configured_i2c_device(
    i2c_master_bus_handle_t bus_handle,
    i2c_master_dev_handle_t *device_handle)
{
    kct_touch_controllers_build_configuration configuration;

    if(bus_handle == NULL || device_handle == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    *device_handle = NULL;
    esp_err_t operation_result =
        kct_touch_controllers_get_build_configuration(&configuration);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    return kct_touch_controllers_add_i2c_device(
        bus_handle,
        configuration.i2c_address,
        configuration.i2c_clock_frequency_hertz,
        device_handle);
}

/// @brief Initialises a touch object using controller and geometry from the
/// selected profile.
/// @param touch_device Caller-owned touch object; initialise it to all-zero
/// before first use.
/// @param device_handle Existing registered I2C device handle; the touch object
/// borrows it.
/// @return ESP_OK on success or an ESP-IDF error code.
esp_err_t kct_touch_controllers_initialize_from_build_config(
    kct_touch_controllers_device *touch_device,
    i2c_master_dev_handle_t device_handle)
{
    kct_touch_controllers_build_configuration configuration;

    if(touch_device == NULL || device_handle == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t operation_result =
        kct_touch_controllers_get_build_configuration(&configuration);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    if(configuration.controller != KCT_TOUCH_CONTROLLERS_CONTROLLER_GT911 &&
        configuration.controller != KCT_TOUCH_CONTROLLERS_CONTROLLER_FT6336U &&
        configuration.controller != KCT_TOUCH_CONTROLLERS_CONTROLLER_CST816S &&
        configuration.controller != KCT_TOUCH_CONTROLLERS_CONTROLLER_CST9220) {
        // Generic controllers require caller-provided register/point decoders.
        return ESP_ERR_NOT_SUPPORTED;
    }

    return kct_touch_controllers_initialize(
        touch_device,
        configuration.controller,
        device_handle,
        configuration.screen_width_pixels,
        configuration.screen_height_pixels);
}

/// @brief Captures the controller, registered I2C device handle, and logical
/// screen dimensions.
/// @param touch_device Caller-owned touch-device instance.
/// @param controller Touch-controller model whose I2C address candidates are
/// probed.
/// @param device_handle Output receiving the registered device handle; caller
/// owns and removes the registration.
/// @param screen_width_pixels Logical horizontal screen size in pixels; must be
/// non-zero.
/// @param screen_height_pixels Logical vertical screen size in pixels; must be
/// non-zero.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
esp_err_t kct_touch_controllers_initialize(
    kct_touch_controllers_device *touch_device,
    kct_touch_controllers_controller controller,
    i2c_master_dev_handle_t device_handle,
    uint16_t screen_width_pixels,
    uint16_t screen_height_pixels)
{
    if(touch_device == NULL
        || device_handle == NULL
        || screen_width_pixels == 0u
        || screen_height_pixels == 0u) {
        return ESP_ERR_INVALID_ARG;
    }

    if(controller != KCT_TOUCH_CONTROLLERS_CONTROLLER_GT911 &&
        controller != KCT_TOUCH_CONTROLLERS_CONTROLLER_FT6336U &&
        controller != KCT_TOUCH_CONTROLLERS_CONTROLLER_CST816S &&
        controller != KCT_TOUCH_CONTROLLERS_CONTROLLER_CST9220) {
        return ESP_ERR_INVALID_ARG;
    }

    if(touch_device->initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    memset(touch_device, 0, sizeof(*touch_device));
    touch_device->controller = controller;
    touch_device->device_handle = device_handle;
    touch_device->screen_width_pixels = screen_width_pixels;
    touch_device->screen_height_pixels = screen_height_pixels;
    touch_device->initialized = true;

    return ESP_OK;
}

/// @brief Initializes a generic controller with a copied callback adapter.
esp_err_t kct_touch_controllers_initialize_generic(
    kct_touch_controllers_device *touch_device,
    i2c_master_dev_handle_t device_handle,
    uint16_t screen_width_pixels,
    uint16_t screen_height_pixels,
    const kct_touch_controllers_generic_driver *driver)
{
    if(touch_device == NULL || device_handle == NULL || driver == NULL ||
        driver->read_product_identifier == NULL || driver->read_points ==
            NULL ||
        screen_width_pixels == 0u || screen_height_pixels == 0u) {
        return ESP_ERR_INVALID_ARG;
    }

    if(touch_device->initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    memset(touch_device, 0, sizeof(*touch_device));
    touch_device->controller = KCT_TOUCH_CONTROLLERS_CONTROLLER_GENERIC;
    touch_device->device_handle = device_handle;
    touch_device->screen_width_pixels = screen_width_pixels;
    touch_device->screen_height_pixels = screen_height_pixels;
    touch_device->generic_driver = *driver;
    touch_device->initialized = true;

    return ESP_OK;
}

/// @brief Initializes a generic adapter using shared YAML profile screen
/// geometry.
esp_err_t kct_touch_controllers_initialize_generic_from_build_config(
    kct_touch_controllers_device *touch_device,
    i2c_master_dev_handle_t device_handle,
    const kct_touch_controllers_generic_driver *driver)
{
    kct_touch_controllers_build_configuration configuration;
    esp_err_t operation_result =
        kct_touch_controllers_get_build_configuration(&configuration);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    if(configuration.controller != KCT_TOUCH_CONTROLLERS_CONTROLLER_GENERIC) {
        return ESP_ERR_NOT_SUPPORTED;
    }

    return kct_touch_controllers_initialize_generic(
        touch_device, device_handle,
        configuration.screen_width_pixels, configuration.screen_height_pixels,
        driver);
}

/// @brief Clears the touch instance while leaving I2C device removal to its
/// handle owner.
/// @param touch_device Caller-owned touch-device instance.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
esp_err_t kct_touch_controllers_deinitialize(kct_touch_controllers_device
    *touch_device)
{
    if(touch_device == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    memset(touch_device, 0, sizeof(*touch_device));

    return ESP_OK;
}

/// @brief Reads the product identifier into a caller-owned buffer of sufficient
/// size.
/// @param touch_device Caller-owned touch-device instance.
/// @param identifier_bytes Caller-owned output buffer for the
/// controller-specific identifier bytes.
/// @param identifier_capacity Number of writable bytes available in the
/// identifier buffer.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
esp_err_t kct_touch_controllers_read_product_identifier(
    kct_touch_controllers_device *touch_device,
    uint8_t *identifier_bytes,
    size_t identifier_capacity)
{
    if(touch_device == NULL || !touch_device->initialized || identifier_bytes
        == NULL ||
        identifier_capacity == 0u) {
        return ESP_ERR_INVALID_ARG;
    }

    if(touch_device->controller == KCT_TOUCH_CONTROLLERS_CONTROLLER_GENERIC) {
        if(touch_device->generic_driver.read_product_identifier == NULL) {
            return ESP_ERR_INVALID_STATE;
        }

        return touch_device->generic_driver.read_product_identifier(
            touch_device, identifier_bytes, identifier_capacity);
    }

    if(touch_device->controller == KCT_TOUCH_CONTROLLERS_CONTROLLER_FT6336U ||
       touch_device->controller == KCT_TOUCH_CONTROLLERS_CONTROLLER_CST816S) {
        // The FT6336U and CST816S each expose a one-byte identification
        // register.
        const uint8_t register_address =
            touch_device->controller ==
                KCT_TOUCH_CONTROLLERS_CONTROLLER_FT6336U ? 0xA3u : 0xA7u;

        return kct_touch_controllers_read_one_byte_register(touch_device,
            register_address, identifier_bytes, 1u);
    }

    if(identifier_capacity < 4u) {
        return ESP_ERR_INVALID_SIZE;
    }

    if(touch_device->controller == KCT_TOUCH_CONTROLLERS_CONTROLLER_CST9220) {
        esp_err_t operation_result =
            kct_touch_controllers_cst9220_initialize_protocol(touch_device);
        if(operation_result != ESP_OK) {
            return operation_result;
        }
        identifier_bytes[0] = touch_device->cst9220_project_identifier;
        identifier_bytes[1] = (touch_device->cst9220_project_identifier >> 8u);
        identifier_bytes[2] = 0x20u;
        identifier_bytes[3] = 0x92u;

        return ESP_OK;
    }

    return kct_touch_controllers_read_registers(touch_device, 0x8140u,
        identifier_bytes, 4u);
}

/// @brief Return the CST816S gesture register without altering touch point
/// state.
esp_err_t
    kct_touch_controllers_cst816s_read_gesture(kct_touch_controllers_device
        *touch_device, uint8_t *gesture)
{
    if(touch_device == NULL || !touch_device->initialized ||
       touch_device->controller != KCT_TOUCH_CONTROLLERS_CONTROLLER_CST816S ||
           gesture == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    return kct_touch_controllers_read_one_byte_register(touch_device, 0x01u,
        gesture, 1u);
}

/// @brief Decode a CST816S single-contact report, skipping release events.
static esp_err_t kct_touch_controllers_cst816s_read_points(
    kct_touch_controllers_device *touch_device, kct_touch_controllers_point
        *touch_points, size_t *touch_point_count)
{
    uint8_t report[6] = {0};
    esp_err_t operation_result = kct_touch_controllers_read_one_byte_register(
        touch_device, 0x01u, report, sizeof(report));
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    const uint8_t contact_count = (report[1] & 0x0Fu);
    if(contact_count > 1u) {
        return ESP_ERR_INVALID_RESPONSE;
    }

    const uint8_t event = (report[2] >> 6u);
    if(contact_count == 0u || (event != 0u && event != 2u)) {
        return ESP_OK;
    }

    touch_points[0].x_position = kct_touch_controllers_limit_coordinate(
        (((report[2] & 0x0Fu) << 8u) | report[3]),
        touch_device->screen_width_pixels);
    touch_points[0].y_position = kct_touch_controllers_limit_coordinate(
        (((report[4] & 0x0Fu) << 8u) | report[5]),
        touch_device->screen_height_pixels);
    touch_points[0].contact_identifier = (report[4] >> 4u);
    touch_points[0].is_pressed = true;
    *touch_point_count = 1u;

    return ESP_OK;
}

/// @brief Read CST9220's 15-byte, two-contact report and ACK current firmware.
static esp_err_t kct_touch_controllers_cst9220_read_points(
    kct_touch_controllers_device *touch_device, kct_touch_controllers_point
        *touch_points,
    size_t touch_point_capacity, size_t *touch_point_count)
{
    esp_err_t operation_result =
        kct_touch_controllers_cst9220_initialize_protocol(touch_device);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    uint8_t report[15] = {0};
    operation_result = kct_touch_controllers_read_registers(touch_device,
        0xD000u, report, sizeof(report));
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    // Current firmware must release the report even if the sample is empty.
    if(!touch_device->cst9220_legacy_protocol) {
        operation_result = kct_touch_controllers_write_register(touch_device,
            0xD000u, 0xABu);
        if(operation_result != ESP_OK) {
            return operation_result;
        }
    }

    bool empty_header = true;
    for(size_t index = 0u; index < 7u; index++) {
        if(report[index] != 0u) {
            empty_header = false;
            break;
        }
    }

    if(empty_header) {
        return ESP_OK;
    }

    if(report[0] == 0xABu || report[6] != 0xABu) {
        return ESP_ERR_NOT_FINISHED;
    }

    const size_t reported_points = (report[5] & 0x7Fu);
    if(reported_points > 2u) {
        return ESP_ERR_INVALID_RESPONSE;
    }

    for(size_t index = 0u; index < reported_points; index++) {
        const uint8_t *point = &report[index == 0u ? 0u : 7u];
        // Status 6/7 marks a pressed contact; release records retain
        // coordinates.
        if(((point[0] & 0x0Fu) >> 1u) != 3u) {
            continue;
        }

        if(*touch_point_count >= touch_point_capacity) {
            break;
        }

        kct_touch_controllers_point *decoded =
            &touch_points[*touch_point_count];
        decoded->contact_identifier = (point[0] >> 4u);
        decoded->x_position = kct_touch_controllers_limit_coordinate(
            ((point[1] << 4u) | (point[3] >> 4u)),
            touch_device->screen_width_pixels);
        decoded->y_position = kct_touch_controllers_limit_coordinate(
            ((point[2] << 4u) | (point[3] & 0x0Fu)),
            touch_device->screen_height_pixels);
        decoded->is_pressed = true;
        ++*touch_point_count;
    }

    return ESP_OK;
}

/// @brief Reads and decodes up to five touch points without writing beyond the
/// controller maximum.
/// @param touch_device Caller-owned touch-device instance.
/// @param touch_points Caller-owned output array for decoded touch points.
/// @param touch_point_capacity Number of touch-point elements available in the
/// output array.
/// @param touch_point_count Output receiving the number of decoded touch
/// points.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
esp_err_t kct_touch_controllers_read_points(
    kct_touch_controllers_device *touch_device,
    kct_touch_controllers_point *touch_points,
    size_t touch_point_capacity,
    size_t *touch_point_count)
{
    if(touch_device == NULL
        || !touch_device->initialized
        || touch_points == NULL
        || touch_point_count == NULL
        || touch_point_capacity == 0u) {
        return ESP_ERR_INVALID_ARG;
    }

    *touch_point_count = 0u;
    size_t points_to_clear = touch_point_capacity < 5u ? touch_point_capacity :
        5u;
    memset(touch_points, 0, points_to_clear * sizeof(*touch_points));

    uint8_t status_register;
    uint8_t point_data[40];
    size_t point_count;
    size_t point_index;
    esp_err_t operation_result;
    if(touch_device->controller == KCT_TOUCH_CONTROLLERS_CONTROLLER_GENERIC) {
        size_t generic_capacity = touch_point_capacity < 5u ?
            touch_point_capacity : 5u;
        if(touch_device->generic_driver.read_points == NULL) {
            return ESP_ERR_INVALID_STATE;
        }

        operation_result = touch_device->generic_driver.read_points(
            touch_device, touch_points, generic_capacity, touch_point_count);
        if(operation_result != ESP_OK) {
            *touch_point_count = 0u;
            return operation_result;
        }

        if(*touch_point_count > generic_capacity) {
            *touch_point_count = 0u;
            return ESP_ERR_INVALID_SIZE;
        }

        for(point_index = 0u; point_index < *touch_point_count; point_index++) {
            touch_points[point_index].x_position =
                kct_touch_controllers_limit_coordinate(
                touch_points[point_index].x_position,
                    touch_device->screen_width_pixels);
            touch_points[point_index].y_position =
                kct_touch_controllers_limit_coordinate(
                touch_points[point_index].y_position,
                    touch_device->screen_height_pixels);
        }

        return ESP_OK;
    }

    if(touch_device->controller == KCT_TOUCH_CONTROLLERS_CONTROLLER_CST816S) {
        return kct_touch_controllers_cst816s_read_points(touch_device,
            touch_points, touch_point_count);
    }

    if(touch_device->controller == KCT_TOUCH_CONTROLLERS_CONTROLLER_CST9220) {
        return kct_touch_controllers_cst9220_read_points(
            touch_device, touch_points, touch_point_capacity,
                touch_point_count);
    }

    if(touch_device->controller == KCT_TOUCH_CONTROLLERS_CONTROLLER_FT6336U) {
        uint8_t ft_data[12];
        size_t accepted = 0u;
        operation_result =
            kct_touch_controllers_read_one_byte_register(touch_device, 0x02u,
                                                   &status_register, 1u);
        if(operation_result != ESP_OK) {
            return operation_result;
        }

        point_count = (status_register & 0x0Fu);
        if(point_count > 2u) {
            return ESP_ERR_INVALID_RESPONSE;
        }
    
        if(point_count == 0u) {
            return ESP_OK;
        }

        operation_result =
            kct_touch_controllers_read_one_byte_register(touch_device, 0x03u,
                                                  ft_data, point_count * 6u);
        if(operation_result != ESP_OK) {
            return operation_result;
        }

        // Decode only the contact records reported by the controller.
        for(point_index = 0u; point_index < point_count; ++point_index) {
            const uint8_t *point = ft_data + point_index * 6u;
            uint8_t event = (point[0] >> 6u);
            // 01=lift, 11=reserved; only down/contact are active.
            if(event != 0u && event != 2u) {
                continue;
            }

            if(accepted >= touch_point_capacity || accepted >= 5u) {
                break;
            }

            touch_points[accepted].x_position =
                kct_touch_controllers_limit_coordinate(
                (((point[0] & 0x0Fu) << 8u) | point[1]),
                touch_device->screen_width_pixels);
            touch_points[accepted].y_position =
                kct_touch_controllers_limit_coordinate(
                (((point[2] & 0x0Fu) << 8u) | point[3]),
                touch_device->screen_height_pixels);
            touch_points[accepted].contact_identifier = (point[2] >> 4u);
            touch_points[accepted].contact_area = point[4];
            touch_points[accepted].is_pressed = true;
            ++accepted;
        }

        *touch_point_count = accepted;

        return ESP_OK;
    }

    operation_result = kct_touch_controllers_read_registers(touch_device,
        0x814Eu, &status_register, 1u);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    if((status_register & 0x80u) == 0u) {
        return ESP_OK;
    }

    point_count = (status_register & 0x0Fu);
    if(point_count > 5u) {
        point_count = 5u;
    }

    if(point_count > touch_point_capacity) {
        point_count = touch_point_capacity;
    }

    if(point_count > 0u) {
        operation_result = kct_touch_controllers_read_registers(
            touch_device,
            0x814Fu,
            point_data,
            point_count * 8u);
        if(operation_result != ESP_OK) {
            return operation_result;
        }
    }

    for(point_index = 0u; point_index < point_count; point_index++) {
        const uint8_t *point_bytes = &point_data[point_index * 8u];
        touch_points[point_index].contact_identifier = point_bytes[0];
        touch_points[point_index].x_position =
            (point_bytes[1] |
                       (point_bytes[2] << 8u));
        touch_points[point_index].y_position =
            (point_bytes[3] |
                       (point_bytes[4] << 8u));
        touch_points[point_index].contact_area =
            (point_bytes[5] |
                       (point_bytes[6] << 8u));
        touch_points[point_index].x_position =
            kct_touch_controllers_limit_coordinate(
            touch_points[point_index].x_position,
            touch_device->screen_width_pixels);
        touch_points[point_index].y_position =
            kct_touch_controllers_limit_coordinate(
            touch_points[point_index].y_position,
            touch_device->screen_height_pixels);
        touch_points[point_index].is_pressed = true;
    }

    operation_result = kct_touch_controllers_write_register(touch_device,
        0x814Eu, 0x00u);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    *touch_point_count = point_count;

    return ESP_OK;
}

// End of file.
