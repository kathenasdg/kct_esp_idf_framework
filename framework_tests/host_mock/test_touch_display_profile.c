///
/// @file test_touch_display_profile.c
///
/// @brief Confirm the profile-based touch/display API owns and releases its I2C
/// bus.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

// Treat the combined touch/display controller as the owner of its configured
// I2C bus. Inject failures to check the reverse-order cleanup contract.
// The real combined touch/display profile controller owns an I2C bus here.
// Mocks count registration, reset and display calls to detect wrong bring-up
// order or leaks when later steps fail.

#include <assert.h>
#include <stdbool.h>
#include <string.h>

#include "kct_touch_display_controller.h"

struct kct_host_i2c_bus { int identity; };
struct kct_host_i2c_device { int identity; };

static struct kct_host_i2c_bus test_bus;
static struct kct_host_i2c_device test_device;

static int bus_created;
static int bus_destroyed;
static int device_registered;
static int device_removed;
static int display_initialised;
static int display_deinitialised;
static int display_cleared;
static int backlight_enabled;
static esp_err_t injected_display_error = ESP_OK;
// Cleanup can fail without transferring I2C ownership to the caller.
static bool fail_bus_destroy;

static kct_device_configuration_profile selected_profile = {
    .touch_runtime_supported = true,
    .touch_selection = KCT_DEVICE_CONFIGURATION_TOUCH_SELECTION_GT911,
    .touch_i2c_data_gpio_number = 8,
    .touch_i2c_clock_gpio_number = 4,
    .touch_reset_gpio_number = 38,
    .touch_interrupt_gpio_number = 3,
    .touch_i2c_address = 93,
    .touch_i2c_clock_frequency_hertz = 100000u
};

/// @details Return the selected GT911 and NV3041A configuration as a shared
/// input.
const kct_device_configuration_profile
    *kct_device_configuration_get_display_controller_boards_build_profile(void)
{
    return &selected_profile;
}

/// @details Translate fixture geometry and pins to the display driver
/// configuration.
esp_err_t kct_display_controllers_get_build_configuration(
    kct_display_controllers_configuration *configuration)
{
    configuration->controller = KCT_DISPLAY_CONTROLLERS_CONTROLLER_NV3041A;
    configuration->bus = KCT_DISPLAY_CONTROLLERS_BUS_QSPI;
    configuration->chip_select_gpio_number = 45;
    configuration->clock_gpio_number = 47;
    configuration->data_gpio_number = 21;
    configuration->qspi_data1_gpio_number = 48;
    configuration->qspi_data2_gpio_number = 40;
    configuration->qspi_data3_gpio_number = 39;
    configuration->panel_width_pixels = 480u;
    configuration->panel_height_pixels = 272u;
    configuration->backlight_gpio_configured = true;
    return ESP_OK;
}

/// @details Assert the configured SDA/SCL pins and record one new bus.
esp_err_t i2c_new_master_bus(const i2c_master_bus_config_t *config,
    i2c_master_bus_handle_t *handle)
{
    assert(config->sda_io_num == 8);
    assert(config->scl_io_num == 4);
    assert(config->flags.enable_internal_pullup);
    *handle = &test_bus;
    bus_created++;
    return ESP_OK;
}

/// @details Allow bus release failure after touch teardown for retry testing.
esp_err_t i2c_del_master_bus(i2c_master_bus_handle_t bus)
{
    assert(bus != NULL);
    if(fail_bus_destroy) {
        return ESP_FAIL;
    }
    bus_destroyed++;
    return ESP_OK;
}

/// @details Return a neutral controller snapshot without reading actual chip
/// capabilities.
esp_err_t kct_esp_microcontrollers_detect(kct_esp_microcontrollers_snapshot
    *result)
{
    memset(result, 0, sizeof(*result));
    return ESP_OK;
}

/// @details Accept a zero-feature request and reject unexpected requirements.
esp_err_t kct_esp_microcontrollers_validate_required_features(
    const kct_esp_microcontrollers_device_snapshot *snapshot,
    uint32_t flags)
{
    assert(snapshot != NULL);
    assert(flags == 0u);
    return ESP_OK;
}

/// @details This reset helper must not be selected for the configured GT911.
esp_err_t kct_touch_controllers_ft6336u_prepare(gpio_num_t reset)
{
    // Reset is not invoked for the configured GT911 profile.
    if(reset == GPIO_NUM_MAX) return ESP_ERR_INVALID_ARG;
    return ESP_OK;
}

/// @details This reset helper must not be selected for the configured GT911.
esp_err_t kct_touch_controllers_cst816s_prepare(gpio_num_t reset)
{
    // Reset is not invoked for the configured GT911 profile.
    if(reset == GPIO_NUM_MAX) return ESP_ERR_INVALID_ARG;
    return ESP_OK;
}

/// @details This reset helper must not be selected for the configured GT911.
esp_err_t kct_touch_controllers_cst9220_prepare(gpio_num_t reset)
{
    // Reset is not invoked for the configured GT911 profile.
    if(reset == GPIO_NUM_MAX) return ESP_ERR_INVALID_ARG;
    return ESP_OK;
}

/// @details Return a device only after the real lifecycle code supplies a
/// positive timeout.
esp_err_t i2c_master_probe(i2c_master_bus_handle_t bus, uint16_t address,
    int timeout)
{
    return bus != NULL && address != 0u && timeout > 0 ? ESP_OK : ESP_FAIL;
}

/// @details Require a valid controller and dimensions when generic setup is
/// requested.
esp_err_t kct_touch_controllers_initialize_generic(
    kct_touch_controllers_device *touch,
    i2c_master_dev_handle_t device,
    uint16_t width,
    uint16_t height,
    const kct_touch_controllers_generic_driver *driver)
{
    return touch != NULL && device != NULL && width > 0u && height > 0u &&
        driver != NULL ? ESP_OK : ESP_ERR_INVALID_ARG;
}

/// @details Assert profile reset GPIO, interrupt GPIO and the selected address.
esp_err_t kct_touch_controllers_gt911_prepare(gpio_num_t reset,
    gpio_num_t interrupt, uint8_t address)
{
    assert(reset == 38 && interrupt == 3 && address == 93u);
    return ESP_OK;
}

/// @details Require the expected GT911 controller rather than accepting any
/// address.
esp_err_t kct_touch_controllers_probe(
    i2c_master_bus_handle_t bus,
    kct_touch_controllers_controller controller,
    uint8_t *address)
{
    assert(bus != NULL);
    assert(controller == KCT_TOUCH_CONTROLLERS_CONTROLLER_GT911);
    *address = 93u;
    return ESP_OK;
}

/// @details Count registration only after a successful probe and exact clock
/// selection.
esp_err_t kct_touch_controllers_add_i2c_device(
    i2c_master_bus_handle_t bus,
    uint8_t address,
    uint32_t clock,
    i2c_master_dev_handle_t *handle)
{
    assert(bus != NULL && address == 93u && clock == 100000u);
    *handle = &test_device;
    device_registered++;
    return ESP_OK;
}

/// @details Clear the registered handle before the parent bus can be deleted.
esp_err_t kct_touch_controllers_remove_i2c_device(i2c_master_dev_handle_t
    *handle)
{
    assert(*handle != NULL);
    *handle = NULL;
    device_removed++;
    return ESP_OK;
}

/// @details Mark the touch instance ready only with the expected GT911 driver.
esp_err_t kct_touch_controllers_initialize(
    kct_touch_controllers_device *touch,
    kct_touch_controllers_controller controller,
    i2c_master_dev_handle_t device,
    uint16_t width,
    uint16_t height)
{
    assert(touch != NULL && controller ==
        KCT_TOUCH_CONTROLLERS_CONTROLLER_GT911);
    assert(device != NULL && width == 480u && height == 272u);
    return ESP_OK;
}

/// @details Complete touch shutdown without implicitly deleting the shared bus.
esp_err_t kct_touch_controllers_deinitialize(kct_touch_controllers_device
    *touch)
{
    assert(touch != NULL);
    return ESP_OK;
}

/// @brief Supply the composite test with the shared display eligibility API.
/// @details Reject invalid display selections before any mock driver
/// initialization.
esp_err_t kct_display_controllers_validate_configuration(
    const kct_display_controllers_configuration *configuration)
{
    if(configuration == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if(configuration->bus != KCT_DISPLAY_CONTROLLERS_BUS_QSPI ||
        configuration->controller !=
            KCT_DISPLAY_CONTROLLERS_CONTROLLER_NV3041A) {
        return ESP_ERR_NOT_SUPPORTED;
    }

    return ESP_OK;
}

/// @details Capture a possible display startup failure after touch has claimed
/// I2C.
esp_err_t kct_display_controllers_initialize(
    kct_display_controllers *display,
    const kct_display_controllers_configuration *config)
{
    assert(config->chip_select_gpio_number == 45);
    display_initialised++;
    if(injected_display_error != ESP_OK) {
        return injected_display_error;
    }
    display->initialized = true;
    display->active_width_pixels = 480u;
    display->active_height_pixels = 272u;
    return ESP_OK;
}

/// @details Report the actual active geometry of the initialized display.
esp_err_t kct_display_controllers_get_dimensions(
    const kct_display_controllers *display,
    uint16_t *width,
    uint16_t *height)
{
    if(display == NULL || !display->initialized || width == NULL || height ==
        NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    *width = display->active_width_pixels;
    *height = display->active_height_pixels;
    return ESP_OK;
}

/// @details Record display teardown separately from touch and I2C teardown.
esp_err_t kct_display_controllers_deinitialize(kct_display_controllers *display)
{
    display->initialized = false;
    display_deinitialised++;
    return ESP_OK;
}

/// @details Enforce full-screen clear bounds before the backlight is turned on.
esp_err_t kct_display_controllers_fill_rectangle(
    kct_display_controllers *display,
    uint16_t x0,
    uint16_t y0,
    uint16_t x1,
    uint16_t y1,
    uint16_t colour)
{
    assert(display->initialized);
    assert(x0 == 0u && y0 == 0u && x1 == 479u && y1 == 271u && colour == 0u);
    display_cleared++;
    return ESP_OK;
}

/// @details Count light-on events after a successful display clear.
esp_err_t kct_display_controllers_set_backlight(kct_display_controllers
    *display, bool enabled)
{
    assert(display->initialized && enabled);
    backlight_enabled++;
    return ESP_OK;
}

/// @details Inspect startup ordering and reverse-order releases across
/// successful and injected-error paths.
int main(void)
{
    // Successful bring-up should create exactly one I2C
    // bus; every failure must release only owned resources.
    kct_touch_display_controller device = {0};

    assert(kct_touch_display_controller_initialize_from_build_profile(&device)
        == ESP_OK);
    assert(bus_created == 1 && device_registered == 1);
    assert(display_cleared == 1 && backlight_enabled == 1);
    assert(display_initialised == 1 && display_deinitialised == 0);
    assert(device.owned_touch_i2c_bus_handle != NULL);
    assert(device.initialized);

    uint16_t width = 0u;
    uint16_t height = 0u;
    assert(kct_touch_display_controller_get_dimensions(&device, &width,
        &height) == ESP_OK);
    assert(width == 480u && height == 272u);

    assert(kct_touch_display_controller_initialize_from_build_profile(&device)
        == ESP_ERR_INVALID_STATE);
    assert(bus_created == 1);

    // The touch device must be removed before the shared bus is destroyed.
    assert(kct_touch_display_controller_deinitialize(&device) == ESP_OK);
    assert(device_removed == 1 && bus_destroyed == 1);
    assert(device.owned_touch_i2c_bus_handle == NULL);

    // A failed display start must release both registered device and bus.
    // The display may fail after the touch bus has already been created.
    injected_display_error = ESP_FAIL;
    assert(kct_touch_display_controller_initialize_from_build_profile(&device)
        == ESP_FAIL);
    assert(bus_created == 2 && bus_destroyed == 2);
    assert(device_registered == 2 && device_removed == 2);
    assert(!device.initialized);

    // Failed I2C bus deletion must keep the handle for a later retry.
    // A second cleanup attempt must finish the outstanding bus deletion.
    fail_bus_destroy = true;
    assert(kct_touch_display_controller_initialize_from_build_profile(&device)
        == ESP_FAIL);
    assert(device.owned_touch_i2c_bus_handle == &test_bus);
    assert(bus_created == 3 && bus_destroyed == 2);

    // F04: manual initialisation must not overwrite the retained bus.
    assert(kct_touch_display_controller_initialize(&device, NULL) ==
        ESP_ERR_INVALID_STATE);
    assert(device.owned_touch_i2c_bus_handle == &test_bus);
    assert(kct_touch_display_controller_initialize_from_build_profile(&device)
        == ESP_ERR_INVALID_STATE);

    fail_bus_destroy = false;
    assert(kct_touch_display_controller_deinitialize(&device) == ESP_OK);
    assert(device.owned_touch_i2c_bus_handle == NULL);
    assert(bus_destroyed == 3);

    // Incomplete profiles must not create an I2C bus at all.
    selected_profile.touch_runtime_supported = false;
    assert(kct_touch_display_controller_initialize_from_build_profile(&device)
        == ESP_ERR_NOT_SUPPORTED);
    assert(bus_created == 3);

    return 0;
}

// End of file.
