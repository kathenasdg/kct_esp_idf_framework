///
/// @file kct_touch_display_controller.h
///
/// @brief Public coordinated touch, display, and microcontroller integration
/// APIs.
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
#include "driver/i2c_master.h"
#include "esp_err.h"

#include "kct_display_controllers.h"
#include "kct_esp_microcontrollers.h"
#include "kct_touch_controllers.h"
#include "kct_device_configuration_display_controllers.h"

/// @brief Describes the display panel, caller-owned I2C bus, touch selection,
/// and feature requirements.
/// @details Physical reset and interrupt pins use gpio_num_t; I2C slave
/// addresses remain uint8_t.
typedef struct {
    /// @brief Display GPIOs, panel geometry and borrowed startup data.
    kct_display_controllers_configuration display_configuration;
    /// @brief Caller-owned I2C bus used for touch detection.
    i2c_master_bus_handle_t touch_i2c_bus_handle;
    /// @brief GT911 RESET output when reset is enabled.
    gpio_num_t gt911_reset_gpio_number;
    /// @brief GT911 INT GPIO for address selection.
    gpio_num_t gt911_interrupt_gpio_number;
    /// @brief FT6336U reset output when enabled.
    gpio_num_t ft6336u_reset_gpio_number;
    /// @brief CST816S reset output when enabled.
    gpio_num_t cst816s_reset_gpio_number;
    /// @brief CST9220 reset output when enabled.
    gpio_num_t cst9220_reset_gpio_number;
    /// @brief Generic touch driver callbacks.
    kct_touch_controllers_generic_driver generic_driver;
    /// @brief Selected touch-controller model.
    kct_device_configuration_touch_selection touch_selection;
    /// @brief Touch I2C device clock frequency.
    uint32_t touch_i2c_clock_frequency_hertz;
    /// @brief Required primary-chip capabilities.
    uint32_t required_microcontroller_feature_flags;
    /// @brief Perform the GT911 RESET/INT startup sequence.
    bool gt911_hardware_reset_enabled;
    uint8_t gt911_i2c_address; ///< GT911 requested seven-bit address.
    bool ft6336u_hardware_reset_enabled; ///< Perform FT6336U hardware reset.
    bool cst816s_hardware_reset_enabled; ///< Perform CST816S hardware reset.
    bool cst9220_hardware_reset_enabled; ///< Perform CST9220 hardware reset.
    /// @brief Seven-bit address of the generic touch device.
    uint8_t generic_i2c_address;
} kct_touch_display_controller_configuration;

/// @brief Tracks both devices and the resources owned by the integrated
/// touch/display component.
typedef struct {
    /// @brief Primary-chip record without an unused companion record.
    kct_esp_microcontrollers_device_snapshot primary_microcontroller;
    /// @brief Owned display instance; its configured GPIOs are released during
    /// composite teardown.
    kct_display_controllers display_device;
    /// @brief Touch instance referring to the registered touch I2C device.
    kct_touch_controllers_device touch_device;
    /// @brief Component-owned registered I2C device handle; removed during
    /// composite teardown.
    i2c_master_dev_handle_t touch_i2c_device_handle;
    /// @brief Bus created by profile initialisation; NULL for caller-owned
    /// buses.
    i2c_master_bus_handle_t owned_touch_i2c_bus_handle;
    /// @brief Touch controller model selected by automatic detection or
    /// explicit selection.
    kct_touch_controllers_controller detected_touch_controller;
    /// @brief GT911 interrupt pin, retained for optional efficient polling.
    gpio_num_t gt911_interrupt_gpio_number;
    /// @brief Seven-bit address found during touch-controller probing.
    uint8_t detected_touch_i2c_address;
    /// @brief True if startup configured that pin as a readable input.
    bool gt911_touch_interrupt_ready;
    /// @brief True while the composite component owns a registered I2C touch
    /// device.
    bool touch_i2c_device_registered;
    /// @brief True when display GPIO setup may have acquired pins requiring
    /// teardown.
    bool display_initialization_attempted;
    /// @brief True only while the component is ready to accept operational API
    /// calls.
    bool initialized;
} kct_touch_display_controller;

///
/// The caller owns the I2C bus and must keep it alive while this component is
/// initialized. This component registers and owns only the touch I2C device.
/// The display GPIO pins and panel initialization table are supplied by the
/// caller through display_configuration. Supply a zero-initialized controller
/// object and deinitialize it before reusing that object.
///
/// @param touch_display_controller Caller-owned composite object; initialise it
/// to all-zero before first use.
/// @param configuration Configuration copied into the component; hardware pin
/// ownership begins during initialisation.
esp_err_t kct_touch_display_controller_initialize(
    kct_touch_display_controller *touch_display_controller,
    const kct_touch_display_controller_configuration *configuration);

/// @brief Initialise the complete touch/display device from the selected YAML
/// profile.
/// @details Creates the required I2C bus, configures the touch controller and
/// display,
///          clears the display to black, then enables the configured backlight.
/// The controller owns the created I2C bus and releases it on deinitialisation.
/// No manual pin assignment, controller selection or bus configuration is
/// needed.
/// @note Only profiles providing supported runtime display and touch
/// configuration
/// can be initialised. The caller may still use the manual API for custom
/// devices.
/// @param touch_display_controller Zero-initialised caller-owned composite
/// device.
/// @return ESP_OK on success, or an error when the profile or hardware is
/// unsuitable.
esp_err_t kct_touch_display_controller_initialize_from_build_profile(
    kct_touch_display_controller *touch_display_controller);

/// @brief Initialise from YAML using an existing caller-owned I2C bus.
/// @details The bus and its lifetime remain the caller's responsibility;
/// the component only owns the I2C touch-device registration.
esp_err_t kct_touch_display_controller_initialize_from_profile_with_bus(
    kct_touch_display_controller *touch_display_controller,
    i2c_master_bus_handle_t bus_handle);

/// @brief Reads touch contacts using the integrated display geometry and touch
/// controller.
/// @param touch_display_controller Caller-owned composite object; initialise it
/// to all-zero before first use.
/// @param touch_points Caller-owned array receiving no more than five touch
/// points.
/// @param touch_point_capacity Number of elements available in the touch-point
/// array.
/// @param touch_point_count Output set to the number of touch points actually
/// returned.
/// @return ESP_OK on success; otherwise an ESP-IDF error code.
esp_err_t kct_touch_display_controller_read_touch_points(
    kct_touch_display_controller *touch_display_controller,
    kct_touch_controllers_point *touch_points,
    size_t touch_point_capacity,
    size_t *touch_point_count);

/// @brief Writes one RGB565 pixel through the integrated display instance.
/// @param touch_display_controller Caller-owned composite object; initialise it
/// to all-zero before first use.
/// @param x_position Horizontal pixel coordinate in the active display
/// orientation.
/// @param y_position Vertical pixel coordinate in the active display
/// orientation.
/// @param rgb565_colour Pixel or fill colour encoded as a 16-bit RGB565 value.
/// @return ESP_OK on success; otherwise an ESP-IDF error code.
esp_err_t kct_touch_display_controller_write_pixel(
    kct_touch_display_controller *touch_display_controller,
    uint16_t x_position,
    uint16_t y_position,
    uint16_t rgb565_colour);

/// @brief Fills a rectangular screen region through the integrated display
/// instance.
/// @param touch_display_controller Caller-owned composite object; initialise it
/// to all-zero before first use.
/// @param x_start Inclusive first horizontal pixel coordinate.
/// @param y_start Inclusive first vertical pixel coordinate.
/// @param x_end Inclusive final horizontal pixel coordinate.
/// @param y_end Inclusive final vertical pixel coordinate.
/// @param rgb565_colour Pixel or fill colour encoded as a 16-bit RGB565 value.
/// @return ESP_OK on success; otherwise an ESP-IDF error code.
esp_err_t kct_touch_display_controller_fill_rectangle(
    kct_touch_display_controller *touch_display_controller,
    uint16_t x_start,
    uint16_t y_start,
    uint16_t x_end,
    uint16_t y_end,
    uint16_t rgb565_colour);

/// @brief Enables or disables the backlight owned by the integrated display.
/// @param touch_display_controller Caller-owned initialised touch/display
/// object.
/// @param enabled True to enable the configured backlight; false to disable it.
/// @return ESP_OK on success, ESP_ERR_NOT_SUPPORTED when no backlight is
/// configured, or another ESP-IDF error.
esp_err_t kct_touch_display_controller_set_backlight(
    kct_touch_display_controller *touch_display_controller,
    bool enabled);

/// @brief Enables or disables colour inversion on the integrated display.
/// @param touch_display_controller Caller-owned initialised touch/display
/// object.
/// @param invert_color_data True to enable colour inversion; false to disable
/// it.
/// @return ESP_OK on success, ESP_ERR_NOT_SUPPORTED when the display controller
/// does not implement inversion, or another ESP-IDF error.
esp_err_t kct_touch_display_controller_invert_color(
    kct_touch_display_controller *touch_display_controller,
    bool invert_color_data);

/// @brief Changes display rotation; raw touch coordinates are not transformed.
/// @note Touch coordinates remain in the sensor's original raw physical axis
///       space (clamped to the pre-rotation panel bounds). Callers must apply a
///       board-calibrated swap/mirror/rotation transform before hit-testing.
/// @param touch_display_controller Caller-owned composite object; initialise it
/// to all-zero before first use.
/// @param rotation Requested logical display rotation.
/// @return ESP_OK on success; otherwise an ESP-IDF error code.
esp_err_t kct_touch_display_controller_set_rotation(
    kct_touch_display_controller *touch_display_controller,
    kct_display_controllers_rotation rotation);

/// @brief Removes the touch device, display resources and any profile-owned I2C
/// bus.
/// @param touch_display_controller Caller-owned composite object; initialise it
/// to all-zero before first use.
esp_err_t kct_touch_display_controller_deinitialize(
    kct_touch_display_controller *touch_display_controller);

/// @brief Read the current logical display dimensions of the integrated device.
/// @param touch_display_controller Initialised combined touch/display instance.
/// @param width_pixels Receives the active display width.
/// @param height_pixels Receives the active display height.
/// @return ESP_OK or ESP_ERR_INVALID_ARG when state or outputs are invalid.
esp_err_t kct_touch_display_controller_get_dimensions(
    const kct_touch_display_controller *touch_display_controller,
    uint16_t *width_pixels,
    uint16_t *height_pixels);

/// @brief Draw an RGB565 bitmap through this component's owned display.
/// @details The pixel buffer is borrowed for the duration of the call.
esp_err_t kct_touch_display_controller_draw_rgb565(
    kct_touch_display_controller *controller, uint16_t x_start,
    uint16_t y_start, uint16_t x_end, uint16_t y_end,
    const uint16_t *pixels, size_t pixel_capacity);

// End of file.
