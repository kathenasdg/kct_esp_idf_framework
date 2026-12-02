///
/// @file kct_touch_controllers.h
///
/// @brief Public I2C touch-controller detection, lifetime, and touch-reading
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

/// @brief Shared I2C expander type, defined by kct_io_expanders.
typedef struct kct_io_expanders_tca9554 kct_io_expanders_tca9554;
#include "esp_err.h"

/// @brief Selects built-in GT911/FT6336U drivers or an application-supplied I2C
/// adapter.
typedef enum {
    KCT_TOUCH_CONTROLLERS_CONTROLLER_GT911 = 0,
    KCT_TOUCH_CONTROLLERS_CONTROLLER_GENERIC,
    KCT_TOUCH_CONTROLLERS_CONTROLLER_FT6336U,
    KCT_TOUCH_CONTROLLERS_CONTROLLER_CST816S,
    KCT_TOUCH_CONTROLLERS_CONTROLLER_CST9220
} kct_touch_controllers_controller;

/// @brief Describes one active or reported touch contact in logical screen
/// coordinates.
typedef struct {
    uint16_t x_position; ///< Touch position along the horizontal screen axis.
    uint16_t y_position; ///< Touch position along the vertical screen axis.
    /// @brief Approximate contact size when reported by the controller.
    uint16_t contact_area;
    /// @brief Controller-assigned identifier for this contact.
    uint8_t contact_identifier;
    /// @brief True when this returned point represents an active contact.
    bool is_pressed;
} kct_touch_controllers_point;

/// @brief One-contact event state; caller owns all storage.
typedef enum {
    KCT_TOUCH_CONTROLLERS_EVENT_NONE = 0,
    KCT_TOUCH_CONTROLLERS_EVENT_PRESS,
    KCT_TOUCH_CONTROLLERS_EVENT_MOVE,
    KCT_TOUCH_CONTROLLERS_EVENT_RELEASE
} kct_touch_controllers_event;

/// @brief Retains the previous primary touch contact without a task/queue.
typedef struct {
    kct_touch_controllers_point previous; ///< Last reported contact.
    bool previously_pressed; ///< Whether a contact was active.
} kct_touch_controllers_event_state;

/// @brief Rotate one point in place using the original panel dimensions.
/// @details Quarter turns are clockwise: 0, 1, 2 or 3. No heap allocation.
/// @note Use this only when touch coordinates are not already transformed.
esp_err_t kct_touch_controllers_transform_point(
    kct_touch_controllers_point *point,
    uint16_t original_width,
    uint16_t original_height,
    uint8_t clockwise_quarter_turns);

/// @brief Turn polled touch points into simple press/move/release events.
/// @details Only the first contact is tracked. No background polling task.
/// @param state Zero-initialised state maintained by the application.
/// @param points Current touch points (NULL is allowed when count is zero).
/// @param count Number of valid points returned by the touch controller.
/// @param event Output for the newly detected primary-contact event.
esp_err_t kct_touch_controllers_get_event(
    kct_touch_controllers_event_state *state,
    const kct_touch_controllers_point *points,
    size_t count,
    kct_touch_controllers_event *event);

/// @brief Optional settings for a steadier touch signal.
/// @details Use zero for immediate presses and releases. The movement
/// threshold is measured in screen pixels, not time.
typedef struct {
    uint16_t minimum_movement_pixels;
    uint8_t stable_sample_count;
} kct_touch_controllers_filter_configuration;

/// @brief State for optional touch filtering; the caller owns this memory.
typedef struct {
    kct_touch_controllers_event_state events;
    kct_touch_controllers_point candidate;
    uint8_t candidate_sample_count;
    uint8_t release_sample_count;
} kct_touch_controllers_filter_state;

/// @brief Read one filtered touch event without a task or heap allocation.
/// @details Repeated samples must agree before a press or release is
/// recognised. Movement smaller than the chosen threshold is ignored. A
/// different contact identifier starts a new press, not a false movement.
/// @param state Zero-initialised caller-owned state.
/// @param configuration Chosen filtering limits; NULL uses immediate events.
/// @param points Current touch contacts; only the first is used.
/// @param count Number of valid contacts.
/// @param event The recognised event, or NONE.
esp_err_t kct_touch_controllers_get_filtered_event(
    kct_touch_controllers_filter_state *state,
    const kct_touch_controllers_filter_configuration *configuration,
    const kct_touch_controllers_point *points, size_t count,
    kct_touch_controllers_event *event);

/// @brief A touch instance passed to adapter callbacks; owned by the
/// application.
typedef struct kct_touch_controllers_device kct_touch_controllers_device;

/// @brief Reads a controller-specific identifier through an
/// application-provided adapter.
/// @note The callback must write no more than identifier_capacity bytes.
typedef esp_err_t (*kct_touch_controllers_generic_identifier_reader)(
    kct_touch_controllers_device *touch_device,
    uint8_t *identifier_bytes,
    size_t identifier_capacity);

/// @brief Reads up to touch_point_capacity decoded contacts through an adapter.
/// @note The callback must not exceed the supplied array capacity and must set
/// the count.
typedef esp_err_t (*kct_touch_controllers_generic_point_reader)(
    kct_touch_controllers_device *touch_device,
    kct_touch_controllers_point *touch_points,
    size_t touch_point_capacity,
    size_t *touch_point_count);

/// @brief Application-owned controller adapter; callbacks are copied on
/// initialization.
typedef struct {
    kct_touch_controllers_generic_identifier_reader read_product_identifier;
    kct_touch_controllers_generic_point_reader read_points;
} kct_touch_controllers_generic_driver;

/// @brief Selected touch controller, borrowed I2C device, and logical geometry.
struct kct_touch_controllers_device {
    kct_touch_controllers_controller controller;
    /// @brief Caller owns the I2C device registration.
    i2c_master_dev_handle_t device_handle;
    /// @brief Used only for KCT_TOUCH_CONTROLLERS_CONTROLLER_GENERIC.
    kct_touch_controllers_generic_driver generic_driver;
    uint16_t screen_width_pixels;
    uint16_t screen_height_pixels;
    /// @brief Read from D204; used to select the report ACK policy.
    uint16_t cst9220_project_identifier;
    bool initialized;
    /// @brief Lazy report-page setup completed successfully.
    bool cst9220_protocol_initialized;
    /// @brief Project 0x542F does not accept the usual report ACK.
    bool cst9220_legacy_protocol;
};

/// @brief Touch-only wiring and geometry extracted from the selected shared
/// device profile.
/// @details GPIO fields use ESP-IDF gpio_num_t; I2C device addresses remain
/// uint8_t.
typedef struct {
    kct_touch_controllers_controller controller;
    gpio_num_t i2c_data_gpio_number;
    gpio_num_t i2c_clock_gpio_number;
    gpio_num_t reset_gpio_number;
    gpio_num_t interrupt_gpio_number;
    i2c_port_num_t i2c_port; ///< Selected I2C controller, normally 0.
    uint32_t i2c_clock_frequency_hertz;
    uint16_t screen_width_pixels;
    uint16_t screen_height_pixels;
    uint8_t i2c_address;
} kct_touch_controllers_build_configuration;

/// @brief Applies GT911 active-low RESET and INT address-selection sequence.
/// @details For 0x5D drive INT low during reset, or high for 0x14; release INT
/// to high-impedance input after RESET rises. RESET remains driven high.
/// @note Call before the initial I2C probe, with no touch device registered.
/// @param reset_gpio_number GT911 active-low reset pin.
/// @param interrupt_gpio_number GT911 interrupt/address-selection pin.
/// @param i2c_address Seven-bit GT911 address, either 0x5D or 0x14.
/// @return ESP_OK on success, or an ESP-IDF GPIO/argument error.
esp_err_t kct_touch_controllers_gt911_prepare(
    gpio_num_t reset_gpio_number,
    gpio_num_t interrupt_gpio_number,
    uint8_t i2c_address);

/// @brief Release an FT6336U from active-low hardware reset before I2C probing.
/// @note No guessed GPIO is used; the caller must supply its board's verified
/// RESET pin.
/// @param reset_gpio_number Connected active-low FT6336U reset GPIO.
/// @return ESP_OK on success, or an argument/GPIO error.
esp_err_t kct_touch_controllers_ft6336u_prepare(gpio_num_t reset_gpio_number);

/// @brief Optionally reset a CST816S before registering it on the I2C bus.
/// @note This is a board-wiring option, not required when the panel performs
/// its own reset.
/// @param reset_gpio_number Verified active-low reset GPIO.
/// @return ESP_OK on success, otherwise an invalid GPIO or GPIO driver error.
esp_err_t kct_touch_controllers_cst816s_prepare(gpio_num_t reset_gpio_number);

/// @brief Optionally reset a CST9220 before registering it on the I2C bus.
/// @param reset_gpio_number Verified active-low reset GPIO.
/// @return ESP_OK on success, otherwise an invalid GPIO or GPIO driver error.
esp_err_t kct_touch_controllers_cst9220_prepare(gpio_num_t reset_gpio_number);

/// @brief Read the latest CST816S gesture byte from its 0x01 register.
/// @note The available gesture codes depend on firmware and the panel
/// configuration.
/// @param touch_device An initialized CST816S touch device.
/// @param gesture Output receiving the controller's raw gesture code.
/// @return ESP_OK, ESP_ERR_INVALID_ARG for a wrong controller, or an I2C error.
esp_err_t
    kct_touch_controllers_cst816s_read_gesture(kct_touch_controllers_device
        *touch_device, uint8_t *gesture);

/// @brief Reads and validates the touch portion of the selected build-time
/// device profile.
/// @param configuration Output receiving controller, wiring, address, clock and
/// screen geometry.
/// @return ESP_OK when the profile contains supported touch runtime data;
/// otherwise an ESP-IDF error code.
esp_err_t
    kct_touch_controllers_get_build_configuration(
        kct_touch_controllers_build_configuration *configuration);

/// @brief Probes the exact I2C address assigned by the selected device profile.
/// @param bus_handle Caller-owned I2C master bus handle.
/// @param detected_touch_i2c_address Output receiving the profile address when
/// the device responds.
/// @return ESP_OK on success or an ESP-IDF error code.
esp_err_t kct_touch_controllers_probe_build_configured(
    i2c_master_bus_handle_t bus_handle,
    uint8_t *detected_touch_i2c_address);

/// @brief Registers the touch device using the selected profile address and I2C
/// clock.
/// @param bus_handle Caller-owned I2C bus handle.
/// @param device_handle Output receiving the registered device handle.
/// @return ESP_OK on success or an ESP-IDF error code.
esp_err_t kct_touch_controllers_add_build_configured_i2c_device(
    i2c_master_bus_handle_t bus_handle,
    i2c_master_dev_handle_t *device_handle);

/// @brief Initialises a touch object using controller and geometry from the
/// selected profile.
/// @param touch_device Caller-owned touch object; initialise it to all-zero
/// before first use.
/// @param device_handle Existing registered I2C device handle; the touch object
/// borrows it.
/// @return ESP_OK on success or an ESP-IDF error code.
esp_err_t kct_touch_controllers_initialize_from_build_config(
    kct_touch_controllers_device *touch_device,
    i2c_master_dev_handle_t device_handle);

/// @brief Probes the supported I2C addresses and identifies the selected touch
/// controller.
/// @param bus_handle Caller-owned ESP-IDF I2C master bus handle.
/// @param controller A built-in touch controller; generic adapters use the
/// profile or an explicit I2C address.
/// @param detected_touch_i2c_address Output receiving the detected
/// touch-controller I2C address.
/// @return ESP_OK on success; otherwise an ESP-IDF error code.
esp_err_t kct_touch_controllers_probe(
    i2c_master_bus_handle_t bus_handle,
    kct_touch_controllers_controller controller,
    uint8_t *detected_touch_i2c_address);

/// @brief Registers the detected touch controller on the caller-owned I2C bus.
/// @param bus_handle Caller-owned ESP-IDF I2C master bus handle.
/// @param device_address Seven-bit I2C slave address for the touch controller.
/// @param clock_frequency_hertz I2C serial clock frequency in hertz; must be
/// non-zero.
/// @param device_handle Output receiving the newly registered I2C device
/// handle; pass its address to the removal function.
/// @return ESP_OK on success; otherwise an ESP-IDF error code.
esp_err_t kct_touch_controllers_add_i2c_device(
    i2c_master_bus_handle_t bus_handle,
    uint8_t device_address,
    uint32_t clock_frequency_hertz,
    i2c_master_dev_handle_t *device_handle);

/// @brief Removes a registered touch-controller device and clears its handle on
/// success.
/// @param device_handle Address of the caller-owned handle; it is set to NULL
/// only after successful removal.
/// @return ESP_OK on success; otherwise an ESP-IDF error code.
esp_err_t kct_touch_controllers_remove_i2c_device(i2c_master_dev_handle_t
    *device_handle);

/// @brief Initialises a touch object using an already registered I2C device.
/// @param touch_device Caller-owned touch object; initialise it to all-zero
/// before first use.
/// @param controller Built-in GT911, FT6336U, CST816S or CST9220 model to
/// configure.
/// @param device_handle Existing registered I2C device handle; the touch object
/// borrows it and does not remove it.
/// @param screen_width_pixels Logical screen width used to clamp reported touch
/// coordinates.
/// @param screen_height_pixels Logical screen height used to clamp reported
/// touch coordinates.
/// @return ESP_OK on success; otherwise an ESP-IDF error code.
esp_err_t kct_touch_controllers_initialize(
    kct_touch_controllers_device *touch_device,
    kct_touch_controllers_controller controller,
    i2c_master_dev_handle_t device_handle,
    uint16_t screen_width_pixels,
    uint16_t screen_height_pixels);

/// @brief Initializes a generic I2C touch controller using application-defined
/// decoders.
/// @details No register layout is assumed; the adapter operates on
/// touch_device->device_handle.
/// The adapter is copied, and its callbacks must remain valid while
/// initialized.
/// @param touch_device Zero-initialized caller-owned touch object.
/// @param device_handle Caller-owned registered I2C device handle.
/// @param screen_width_pixels Logical screen width used to clamp coordinates.
/// @param screen_height_pixels Logical screen height used to clamp coordinates.
/// @param driver Callback adapter supplying identifier and touch-point reading.
/// @return ESP_OK on success, otherwise an argument or state error.
esp_err_t kct_touch_controllers_initialize_generic(
    kct_touch_controllers_device *touch_device,
    i2c_master_dev_handle_t device_handle,
    uint16_t screen_width_pixels,
    uint16_t screen_height_pixels,
    const kct_touch_controllers_generic_driver *driver);

/// @brief Initializes a generic I2C touch adapter with geometry from the
/// selected profile.
/// @note The selected profile must explicitly enable the generic touch
/// controller.
esp_err_t kct_touch_controllers_initialize_generic_from_build_config(
    kct_touch_controllers_device *touch_device,
    i2c_master_dev_handle_t device_handle,
    const kct_touch_controllers_generic_driver *driver);

/// @brief Clears touch state without removing the caller-managed I2C device
/// registration.
/// @param touch_device Caller-owned touch object; initialise it to all-zero
/// before first use.
/// @return ESP_OK on success; otherwise an ESP-IDF error code.
esp_err_t kct_touch_controllers_deinitialize(kct_touch_controllers_device
    *touch_device);

/// @brief Reads the controller-specific product identifier into a caller
/// buffer.
/// @note GT911 returns four bytes; FT6336U returns one CHIP_ID byte; generic
/// adapters decide.
/// @param touch_device Caller-owned touch object; initialise it to all-zero
/// before first use.
/// @param identifier_bytes Caller-owned buffer receiving the controller product
/// identifier.
/// @param identifier_capacity Number of bytes available in the
/// product-identifier buffer.
/// @return ESP_OK on success; otherwise an ESP-IDF error code.
esp_err_t kct_touch_controllers_read_product_identifier(
    kct_touch_controllers_device *touch_device,
    uint8_t *identifier_bytes,
    size_t identifier_capacity);

/// @brief Reads and decodes up to five active touch contacts using GT911 or a
/// generic adapter.
/// @param touch_device Caller-owned touch object; initialise it to all-zero
/// before first use.
/// @param touch_points Caller-owned array receiving no more than five touch
/// points.
/// @param touch_point_capacity Number of elements available in the touch-point
/// array.
/// @param touch_point_count Output set to the number of touch points actually
/// returned.
/// @return ESP_OK on success; otherwise an ESP-IDF error code.
esp_err_t kct_touch_controllers_read_points(
    kct_touch_controllers_device *touch_device,
    kct_touch_controllers_point *touch_points,
    size_t touch_point_capacity,
    size_t *touch_point_count);

/// @brief Caller-owned, YAML-configured touch controller with a managed I2C
/// bus.
/// @details The low-level touch device remains small and borrows its I2C
/// registration.
/// Only applications selecting the one-call profile interface pay for two
/// additional I2C handles. Do not share this owned bus with another driver;
/// use kct_touch_display_controller for an integrated touch/display device.
typedef struct {
    /// @brief Decoded touch state, using the managed registration.
    kct_touch_controllers_device touch_device;
    /// @brief I2C bus owned by this profile instance.
    i2c_master_bus_handle_t bus_handle;
    /// @brief I2C registration owned by this profile instance.
    i2c_master_dev_handle_t device_handle;
    bool bus_owned; ///< True only for a bus created by this component.
} kct_touch_controllers_profile_device;

/// @brief Initialise touch from the selected device YAML, including bus, reset
/// and probe.
/// @param profile_device Zero-initialised caller-owned profile instance.
/// @return ESP_OK if the configured built-in controller responds; otherwise an
/// error.
/// @note Generic touch adapters still require their explicit callback-based
/// API.
esp_err_t kct_touch_controllers_profile_initialize(
    kct_touch_controllers_profile_device *profile_device);

/// @brief Initialise a selected touch profile using an existing I2C bus.
/// @details The caller retains ownership of the bus, which is never deleted.
esp_err_t kct_touch_controllers_profile_initialize_with_bus(
    kct_touch_controllers_profile_device *profile_device,
    i2c_master_bus_handle_t bus_handle);

/// @brief Release the touch registration and owned I2C bus in dependency order.
/// @param profile_device Profile instance to release; safe to call again after
/// success.
/// @return ESP_OK, or a cleanup error that can be retried using the same
/// object.
esp_err_t kct_touch_controllers_profile_deinitialize(
    kct_touch_controllers_profile_device *profile_device);

/// @brief Obtain current touch contacts from an initialised YAML profile
/// instance.
/// @param profile_device Initialised caller-owned touch profile.
/// @param touch_points Caller-owned array for the returned contacts.
/// @param touch_point_capacity Number of available array elements.
/// @param touch_point_count Receives the number of reported contacts.
/// @return ESP_OK, ESP_ERR_NOT_FINISHED, or an I2C/controller error.
esp_err_t kct_touch_controllers_profile_get_points(
    kct_touch_controllers_profile_device *profile_device,
    kct_touch_controllers_point *touch_points,
    size_t touch_point_capacity,
    size_t *touch_point_count);

/// @brief Start Waveshare GT911 after resetting it through TCA9554.
/// @details Both the I2C bus and expander remain caller-owned. Use the
/// same expander object that controls ST7701S and ES8311 speaker enable.
esp_err_t kct_touch_controllers_profile_initialize_with_expander(
    kct_touch_controllers_profile_device *profile_device,
    i2c_master_bus_handle_t bus_handle,
    kct_io_expanders_tca9554 *expander);

// End of file.
