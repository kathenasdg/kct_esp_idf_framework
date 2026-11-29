///
/// @file test_touch_profile_lifecycle.c
///
/// @brief Verify YAML touch setup, ownership, cleanup and point access.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

// Drive the touch profile helper through discovery, registration and teardown.
// Failure injection checks that no borrowed resource is released twice.
// A configured touch controller retains and releases its borrowed I2C
// resources in stages. Error switches deliberately fail probing, startup or
// removal so retries can be distinguished from double frees.

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>

#include "kct_device_configuration.h"
#include "kct_touch_controllers.h"

struct kct_host_i2c_bus { int identity; };
struct kct_host_i2c_device { int identity; };

static struct kct_host_i2c_bus test_bus = {1};
static struct kct_host_i2c_device test_device = {1};

static int bus_created;
static int bus_deleted;
static int device_added;
static int device_removed;
static int prepare_called;
static int read_called;
static bool generic_profile;
// Fault switches separate probe, startup and deregistration errors.
static bool fail_probe;
static bool fail_initialize;
static bool fail_remove;

/// @brief Supply no named Waveshare board in the legacy touch fixture.
const kct_device_configuration_profile *
kct_device_configuration_get_display_controller_boards_build_profile(void)
{
    return NULL;
}

/// @brief Supply the selected Guition-style touch hardware in a compact
/// fixture.
/// @details Return configurable build profile fields without claiming I2C
/// resources.
esp_err_t kct_touch_controllers_get_build_configuration(
    kct_touch_controllers_build_configuration *configuration)
{
    if(configuration == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    configuration->controller = generic_profile ?
        KCT_TOUCH_CONTROLLERS_CONTROLLER_GENERIC :
        KCT_TOUCH_CONTROLLERS_CONTROLLER_GT911;
    configuration->i2c_data_gpio_number = 8;
    configuration->i2c_clock_gpio_number = 4;
    configuration->reset_gpio_number = 38;
    configuration->interrupt_gpio_number = 3;
    configuration->i2c_address = 0x5Du;
    configuration->i2c_port = I2C_NUM_1;
    configuration->i2c_clock_frequency_hertz = 100000u;
    configuration->screen_width_pixels = 480u;
    configuration->screen_height_pixels = 272u;

    return ESP_OK;
}

/// @brief Record the configured GT911 reset and address-selection sequence.
/// @details Require the intended GT911 address selection and reset pins.
esp_err_t kct_touch_controllers_gt911_prepare(
    gpio_num_t reset_gpio, gpio_num_t interrupt_gpio, uint8_t address)
{
    assert(reset_gpio == 38 && interrupt_gpio == 3 && address == 0x5Du);
    prepare_called++;
    return ESP_OK;
}

/// @brief Provide optional reset stubs for the other built-in controllers.
/// @details Provide an alternate reset stub for unsupported selection checks.
esp_err_t kct_touch_controllers_ft6336u_prepare(gpio_num_t reset_gpio)
{
    return reset_gpio >= 0 ? ESP_OK : ESP_ERR_INVALID_ARG;
}

/// @details Provide an alternate reset stub for unsupported selection checks.
esp_err_t kct_touch_controllers_cst816s_prepare(gpio_num_t reset_gpio)
{
    return reset_gpio >= 0 ? ESP_OK : ESP_ERR_INVALID_ARG;
}

/// @details Provide an alternate reset stub for unsupported selection checks.
esp_err_t kct_touch_controllers_cst9220_prepare(gpio_num_t reset_gpio)
{
    return reset_gpio >= 0 ? ESP_OK : ESP_ERR_INVALID_ARG;
}

/// @brief Verify the bus is created from YAML and does not use guessed pins.
/// @details Enforce YAML port and pin selection; count bus ownership
/// transitions.
esp_err_t i2c_new_master_bus(
    const i2c_master_bus_config_t *configuration,
    i2c_master_bus_handle_t *handle)
{
    assert(configuration->i2c_port == I2C_NUM_1);
    assert(configuration->sda_io_num == 8);
    assert(configuration->scl_io_num == 4);
    assert(configuration->flags.enable_internal_pullup);
    assert(handle != NULL);
    bus_created++;
    *handle = &test_bus;
    return ESP_OK;
}

/// @brief Count a bus release, which must follow device removal.
/// @details Refuse to free the bus while a registered device still exists.
esp_err_t i2c_del_master_bus(i2c_master_bus_handle_t handle)
{
    assert(handle == &test_bus);
    assert(device_added == device_removed);
    bus_deleted++;
    return ESP_OK;
}

/// @brief Simulate the exact-address probe succeeding or failing.
/// @details Simulate device detection failing before I2C registration.
esp_err_t kct_touch_controllers_probe_build_configured(
    i2c_master_bus_handle_t handle,
    uint8_t *detected_address)
{
    assert(handle == &test_bus && detected_address != NULL);

    if(fail_probe) {
        return ESP_ERR_NOT_FOUND;
    }

    *detected_address = 0x5Du;
    return ESP_OK;
}

/// @brief Record device registration after a successful probe.
/// @details Count successful registration and return the one test device
/// handle.
esp_err_t kct_touch_controllers_add_build_configured_i2c_device(
    i2c_master_bus_handle_t handle,
    i2c_master_dev_handle_t *registered_device)
{
    assert(handle == &test_bus && registered_device != NULL);
    device_added++;
    *registered_device = &test_device;
    return ESP_OK;
}

/// @brief Emulate built-in touch initialisation and an injected failure.
/// @details Fail touch startup on demand after I2C registration.
esp_err_t kct_touch_controllers_initialize_from_build_config(
    kct_touch_controllers_device *touch,
    i2c_master_dev_handle_t registered_device)
{
    assert(touch != NULL && registered_device == &test_device);

    if(fail_initialize) {
        return ESP_FAIL;
    }

    touch->device_handle = registered_device;
    touch->initialized = true;
    return ESP_OK;
}

/// @brief Clear only touch state, leaving registration teardown to the profile.
/// @details Release touch runtime state but not the outer bus or device
/// resources.
esp_err_t kct_touch_controllers_deinitialize(kct_touch_controllers_device
    *touch)
{
    assert(touch != NULL);
    touch->initialized = false;
    touch->device_handle = NULL;
    return ESP_OK;
}

/// @brief Check retry behaviour when I2C deregistration initially fails.
/// @details A failed removal must keep its handle for a subsequent cleanup
/// attempt.
esp_err_t kct_touch_controllers_remove_i2c_device(i2c_master_dev_handle_t
    *handle)
{
    assert(handle != NULL && *handle == &test_device);

    if(fail_remove) {
        return ESP_FAIL;
    }

    device_removed++;
    *handle = NULL;
    return ESP_OK;
}

/// @brief Return one contact without making a hardware transfer.
/// @details Return one deterministic press to verify runtime point forwarding.
esp_err_t kct_touch_controllers_read_points(
    kct_touch_controllers_device *touch,
    kct_touch_controllers_point *points,
    size_t capacity,
    size_t *count)
{
    assert(touch->initialized && capacity > 0u && points != NULL && count !=
        NULL);
    read_called++;
    points[0].x_position = 123u;
    points[0].y_position = 45u;
    *count = 1u;
    return ESP_OK;
}

/// @brief Exercise normal operation, invalid reuse and each failure path.
/// @details A partially initialised touch profile must retain enough state for
/// safe cleanup retry.
int main(void)
{
    // Check invalid profile rejection, normal point reading,
    // retry after failures and repeat-safe teardown.
    kct_touch_controllers_profile_device touch = {0};
    kct_touch_controllers_point point = {0};
    size_t count = 0u;

    assert(kct_touch_controllers_profile_initialize(NULL) ==
        ESP_ERR_INVALID_ARG);
    assert(kct_touch_controllers_profile_get_points(&touch, &point, 1u,
        &count) == ESP_ERR_INVALID_STATE);

    // Generic profiles carry no physical I2C pins and must not allocate a bus.
    generic_profile = true;
    assert(kct_touch_controllers_profile_initialize(&touch) ==
        ESP_ERR_NOT_SUPPORTED);
    assert(bus_created == 0);
    generic_profile = false;

    assert(kct_touch_controllers_profile_initialize(&touch) == ESP_OK);
    assert(prepare_called == 1 && bus_created == 1 && device_added == 1);
    assert(touch.touch_device.initialized);
    assert(kct_touch_controllers_profile_initialize(&touch) ==
        ESP_ERR_INVALID_STATE);
    assert(kct_touch_controllers_profile_get_points(&touch, &point, 1u,
        &count) == ESP_OK);
    assert(count == 1u && point.x_position == 123u && read_called == 1);

    // A failed removal must not pretend the I2C device has been released.
    fail_remove = true;
    assert(kct_touch_controllers_profile_deinitialize(&touch) == ESP_FAIL);
    assert(bus_deleted == 0);
    assert(touch.device_handle == &test_device);
    fail_remove = false;
    assert(kct_touch_controllers_profile_deinitialize(&touch) == ESP_OK);
    assert(bus_deleted == 1 && device_removed == 1);
    assert(kct_touch_controllers_profile_deinitialize(&touch) == ESP_OK);

    fail_probe = true;
    assert(kct_touch_controllers_profile_initialize(&touch) ==
        ESP_ERR_NOT_FOUND);
    assert(bus_created == 2 && bus_deleted == 2 && device_added == 1);
    fail_probe = false;

    // Failure after registration still requires later deregistration.
    fail_initialize = true;
    assert(kct_touch_controllers_profile_initialize(&touch) == ESP_FAIL);
    assert(bus_created == 3 && bus_deleted == 3 && device_added == 2 &&
        device_removed == 2);
    fail_initialize = false;

    assert(kct_touch_controllers_profile_initialize(&touch) == ESP_OK);
    assert(kct_touch_controllers_profile_deinitialize(&touch) == ESP_OK);
    assert(bus_created == bus_deleted && device_added == device_removed);

    // The caller-owned bus must never be deleted by profile teardown.
    int deleted_before = bus_deleted;
    assert(kct_touch_controllers_profile_initialize_with_bus(&touch,
        &test_bus) == ESP_OK);
    assert(!touch.bus_owned);
    assert(kct_touch_controllers_profile_deinitialize(&touch) == ESP_OK);
    assert(bus_deleted == deleted_before);
    assert(touch.bus_handle == NULL);

    fail_probe = true;
    assert(kct_touch_controllers_profile_initialize_with_bus(&touch,
        &test_bus) == ESP_ERR_NOT_FOUND);
    assert(bus_deleted == deleted_before);
    fail_probe = false;

    return 0;
}

// End of file.
