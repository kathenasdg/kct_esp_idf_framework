///
/// @file kct_display_controllers.h
///
/// @brief Public configuration and drawing APIs for supported display
/// controllers.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_lcd_panel_ops.h"
#include "esp_err.h"

/// @brief Borrowed expander used for off-MCU serial control lines.
typedef struct kct_io_expanders_tca9554 kct_io_expanders_tca9554;

/// @brief Logical active polarity of a display backlight output.
typedef enum {
    KCT_DISPLAY_CONTROLLERS_BACKLIGHT_ACTIVE_LEVEL_LOW = 0,
    KCT_DISPLAY_CONTROLLERS_BACKLIGHT_ACTIVE_LEVEL_HIGH = 1
} kct_display_controllers_backlight_active_level;

/// @brief Identifies a supported LCD controller integrated by the display
/// component.
typedef enum {
    /// @brief NV3041A display controller on hardware QSPI.
    KCT_DISPLAY_CONTROLLERS_CONTROLLER_NV3041A = 0,
    /// @brief Retained for panels with caller-supplied initialization
    /// sequences.
    KCT_DISPLAY_CONTROLLERS_CONTROLLER_ILI6485 = 1,
    /// @brief 9-bit 3-wire SPI initialization with 16-bit parallel RGB scanout.
    KCT_DISPLAY_CONTROLLERS_CONTROLLER_ST7701S = 2,
    /// @brief 4-wire software SPI with RGB565 frame-memory writes.
    KCT_DISPLAY_CONTROLLERS_CONTROLLER_ST7796S = 3,
    /// @brief 16-bit 3-wire SPI register setup; parallel RGB565 scanout.
    KCT_DISPLAY_CONTROLLERS_CONTROLLER_ST7262 = 4,
    /// @brief AMOLED controller on hardware QSPI with panel-specific startup.
    KCT_DISPLAY_CONTROLLERS_CONTROLLER_CO5300 = 5
} kct_display_controllers_controller;

/// @brief Selects the on-wire display transport. Software SPI remains the
/// default.
typedef enum {
    KCT_DISPLAY_CONTROLLERS_BUS_SOFTWARE_SPI = 0,
    KCT_DISPLAY_CONTROLLERS_BUS_QSPI = 1,
    /// @brief ST7701S: 3-wire SPI commands, RGB565 parallel pixel stream.
    KCT_DISPLAY_CONTROLLERS_BUS_RGB = 2,
    /// @brief Four-pin display SPI using the ESP-IDF SPI master driver.
    /// @note The four pins are clock, MOSI, chip select and data/command.
    KCT_DISPLAY_CONTROLLERS_BUS_HARDWARE_SPI = 3
} kct_display_controllers_bus;

/// @brief Defines the four logical orientations supported by the display API.
typedef enum {
    /// @brief Represents display rotation zero.
    KCT_DISPLAY_CONTROLLERS_ROTATION_ZERO = 0,
    /// @brief Represents display rotation ninety.
    KCT_DISPLAY_CONTROLLERS_ROTATION_NINETY,
    /// @brief Represents display rotation one hundred eighty.
    KCT_DISPLAY_CONTROLLERS_ROTATION_ONE_HUNDRED_EIGHTY,
    KCT_DISPLAY_CONTROLLERS_ROTATION_TWO_HUNDRED_SEVENTY
} kct_display_controllers_rotation;

/// @brief Describes one command, optional data payload, and post-command delay.
typedef struct {
    /// @brief Caller-owned data payload for a display initialisation command.
    const uint8_t *data_bytes;
    size_t data_size; ///< Number of payload bytes in this command.
    /// @brief Optional delay to wait after transmitting this command.
    uint32_t delay_after_milliseconds;
    uint8_t command; ///< Display-controller command byte.
} kct_display_controllers_initialization_command;

/// @brief Physical 16-bit RGB interface wiring and exact panel blanking
/// timings.
/// @note All RGB GPIOs and timings must be taken from the panel/board
/// schematic.
/// @note The init SPI pins may overlap RGB pins because init runs before RGB
/// starts.
typedef struct {
    gpio_num_t pclk_gpio_number;
    gpio_num_t hsync_gpio_number;
    gpio_num_t vsync_gpio_number;
    gpio_num_t de_gpio_number;
    gpio_num_t data_gpio_numbers[16]; ///< D0..D15 in RGB565 bus order.
    uint32_t pixel_clock_hertz;
    uint16_t hsync_pulse_width;
    uint16_t hsync_back_porch;
    uint16_t hsync_front_porch;
    uint16_t vsync_pulse_width;
    uint16_t vsync_back_porch;
    uint16_t vsync_front_porch;
    /// @brief Required when internal RAM cannot hold a full RGB565 frame.
    bool framebuffer_in_psram;
} kct_display_controllers_rgb_configuration;

/// @brief Describes the panel, GPIO bus, orientation, and optional
/// initialisation sequence.
/// @note Set color_inversion_enabled to apply the device's preferred initial
/// colour state after panel setup.
typedef struct {
    /// @brief LCD controller model selected for this panel.
    kct_display_controllers_controller controller;
    /// @brief Software SPI, hardware four-pin SPI, QSPI, or RGB.
    kct_display_controllers_bus bus;
    gpio_num_t chip_select_gpio_number; ///< Display chip-select output.
    gpio_num_t clock_gpio_number; ///< Display SPI clock output.
    gpio_num_t data_gpio_number; ///< Display SPI MOSI / QSPI D0.
    /// @brief SPI data/command GPIO; GPIO_NUM_NC for QSPI or RGB.
    gpio_num_t data_command_gpio_number;
    /// @brief QSPI D1 (SPI MISO), ignored for software SPI.
    gpio_num_t qspi_data1_gpio_number;
    /// @brief QSPI D2 (SPI WP), ignored for software SPI.
    gpio_num_t qspi_data2_gpio_number;
    /// @brief QSPI D3 (SPI HD), ignored for software SPI.
    gpio_num_t qspi_data3_gpio_number;
    /// @brief Optional display reset output, or GPIO_NUM_NC.
    gpio_num_t reset_gpio_number;
    gpio_num_t backlight_gpio_number; ///< Optional backlight output.
    /// @brief Hardware SPI or QSPI clock rate in hertz.
    uint32_t qspi_clock_frequency_hertz;
    /// @brief Software-SPI half clock period.
    uint32_t clock_half_period_microseconds;
    kct_display_controllers_rotation rotation; ///< Initial panel orientation.
    /// @brief Borrowed RGB settings; NULL for non-RGB transports.
    const kct_display_controllers_rgb_configuration *rgb;
    /// @brief Borrowed expander for ST7701S serial control, or NULL.
    /// @note When non-NULL, chip-select, clock and data are expander lines.
    kct_io_expanders_tca9554 *serial_control_expander;
    /// @brief Borrowed startup commands.
    const kct_display_controllers_initialization_command
        *initialization_commands;
    /// @brief Number of borrowed startup commands.
    size_t initialization_command_count;
    uint16_t panel_width_pixels; ///< Physical panel width before rotation.
    uint16_t panel_height_pixels; ///< Physical panel height before rotation.
    bool st7701s_spi_falling_edge; ///< RGB initialisation SPI edge selection.
    /// @brief Electrical level enabling the backlight.
    uint8_t backlight_active_level;
    /// @brief True if the backlight output is present.
    bool backlight_gpio_configured;
    /// @brief Enable colour inversion during initialisation.
    bool color_inversion_enabled;
    /// @brief SPI host: 0/default or 1=SPI2, 2=SPI3.
    uint8_t qspi_host;
} kct_display_controllers_configuration;

/// @brief Caller-owned descriptor for one native asynchronous transfer.
/// @note Do not modify, move or submit this object elsewhere while outstanding.
typedef struct {
    spi_transaction_ext_t transaction;
} kct_display_controllers_transfer;

/// @brief Tracks a display configuration and the GPIO resources currently
/// captured by it.
typedef struct {
    /// @brief Copy of panel and GPIO settings, with borrowed command pointers
    /// cleared after setup.
    kct_display_controllers_configuration configuration;
    /// @brief Recursive mutex serializing complete display operations (task
    /// context only).
    SemaphoreHandle_t transaction_mutex;
    /// @brief SPI device handle owned by hardware SPI or QSPI.
    spi_device_handle_t qspi_device;
    /// @brief Borrowed transfer descriptor; non-NULL until collected.
    kct_display_controllers_transfer *async_transfer;
    /// @brief Mutually exclusive borrowed storage, selected by display bus.
    union {
        /// @brief Optional QSPI DMA scratch buffer (application-owned).
        uint8_t *qspi_scratch_buffer;
        /// @brief Native RGB565 scanout memory (LCD-driver-owned).
        uint16_t *rgb_framebuffer;
    };
    /// @brief Two QSPI buffers, or one reusable SPI transport buffer.
    /// @note The display owns these until fast mode is disabled or closed.
    uint8_t *qspi_dma_buffers[2];
    size_t qspi_dma_capacity_bytes;
    /// @brief RGB panel handle owned by ST7701S transport.
    esp_lcd_panel_handle_t rgb_panel;
    /// @brief Current logical width after applying the selected rotation.
    uint16_t active_width_pixels;
    /// @brief Current logical height after applying the selected rotation.
    uint16_t active_height_pixels;
    /// @brief True only while the component is ready to accept operational API
    /// calls.
    bool initialized;
    /// @brief True while this object retains ownership of configured resources
    /// requiring teardown.
    bool configuration_captured;
    /// @brief True while the configured backlight output is at its active
    /// level.
    bool backlight_enabled;
    bool qspi_fast_transfers_enabled;
    /// @brief Whether the SPI bus is owned by this display instance.
    bool qspi_bus_owned;
    /// @brief Command associated with subsequent
    /// kct_display_controllers_write_data calls.
    uint8_t qspi_last_command;
    /// @brief Whether the QSPI raw-data API has a valid preceding command.
    bool qspi_command_issued;
    /// @brief Exclusive direct-rendering lease; block other pixel writers.
    bool rgb_framebuffer_leased;
} kct_display_controllers;

/// @brief Borrow the single native RGB565 RGB scanout framebuffer.
/// @details Task context only. Exclusive until release. No allocation or
/// copy. The caller must serialize its writes and flushes, and release before
/// panel teardown. Scanout may read concurrently (visible tearing possible).
/// Non-RGB displays, unsupported geometry and unavailable memory fail.
/// @param pixels Output driver-owned, tightly packed framebuffer base.
/// @param bytes Output complete framebuffer size in bytes.
esp_err_t kct_display_controllers_rgb_acquire_framebuffer(
    kct_display_controllers *display, uint16_t **pixels, size_t *bytes);

/// @brief Publish an inclusive dirty rectangle in the leased framebuffer.
/// @details Uses the LCD driver's in-place cache writeback path; no pixel
/// copy. The pointer must be the exact acquired framebuffer base.
esp_err_t kct_display_controllers_rgb_flush_framebuffer(
    kct_display_controllers *display, const uint16_t *pixels,
    uint16_t x_start, uint16_t y_start, uint16_t x_end, uint16_t y_end);

/// @brief End a direct-rendering lease without freeing panel-owned memory.
esp_err_t kct_display_controllers_rgb_release_framebuffer(
    kct_display_controllers *display, const uint16_t *pixels);

/// @brief Validate display bus, controller, GPIO and panel configuration.
/// @details Performs no hardware operations. Both the standalone and combined
/// controllers use this single eligibility and configuration check.
/// @param configuration Borrowed display configuration to check.
/// @return ESP_OK, ESP_ERR_INVALID_ARG or ESP_ERR_NOT_SUPPORTED.
esp_err_t kct_display_controllers_validate_configuration(
    const kct_display_controllers_configuration *configuration);

/// @note Drawing and command APIs serialize whole logical transfers with a
/// recursive FreeRTOS mutex.
/// They must be called from tasks, not ISRs. Initialization and
/// deinitialization
/// require exclusive ownership: no other task may use or wait on the display
/// while
/// either lifecycle operation is in progress; the caller owns object lifetime.
/// @brief Initialises a zero-initialised display object and runs its panel
/// command sequence.
/// @param display Caller-owned display object; initialise it to all-zero before
/// first use.
/// @param configuration Configuration copied into the component; hardware pin
/// ownership begins during initialisation.
/// @return ESP_OK on success; otherwise an ESP-IDF error code.
esp_err_t kct_display_controllers_initialize(
    kct_display_controllers *display,
    const kct_display_controllers_configuration *configuration);

/// @brief Prepare display settings from the selected compile-time YAML profile.
/// @details The profile provides the controller, bus, GPIO pins, resolution and
/// rotation.
///          No application-side mapping of YAML fields is required.
/// @note RGB profiles needing extra panel timings must use the manual
/// configuration API
///       until their timings are represented in the YAML schema.
/// @param configuration Caller-owned configuration receiving the prepared
/// values.
/// @return ESP_OK when complete; an error if the selected profile cannot be
/// used.
esp_err_t kct_display_controllers_get_build_configuration(
    kct_display_controllers_configuration *configuration);

/// @brief Initialise the display using the selected YAML without assembling a
/// configuration.
/// @details Clears the panel to black and enables the configured backlight on
/// success.
/// @param display Zero-initialised caller-owned display object.
/// @return ESP_OK when initialisation succeeded; an error otherwise.
esp_err_t kct_display_controllers_initialize_from_build_profile(
    kct_display_controllers *display);

/// @brief Set or clear an optional caller-owned QSPI DMA scratch buffer.
/// @details A suitable buffer prevents a temporary heap allocation during
/// each pixel-stream operation. Pass NULL to restore temporary allocation.
/// @note The buffer must be at least 512 bytes, DMA-capable, correctly aligned
/// for the SPI master and remain valid until replaced or deinitialised.
/// @note Do not share this buffer between active displays. Calls must come
/// from task context and may wait for a pending drawing operation.
/// @param display Initialised QSPI display instance.
/// @param buffer Caller-owned DMA-capable buffer, or NULL to use the heap.
/// @param capacity Allocated buffer size in bytes; ignored when buffer is NULL.
/// @return ESP_OK, ESP_ERR_INVALID_ARG, ESP_ERR_INVALID_STATE or
/// ESP_ERR_NOT_SUPPORTED.
/// @brief Enable reusable, queued QSPI pixel transfers for active graphics.
/// @details Two internal DMA buffers are retained until disabled or display
/// deinitialisation. If memory is limited, the operation fails cleanly and
/// existing synchronous transfers remain available. No hidden task is used.
/// @note Other display buses return ESP_ERR_NOT_SUPPORTED.
esp_err_t kct_display_controllers_set_fast_qspi_transfers(
    kct_display_controllers *display, bool enabled);

esp_err_t kct_display_controllers_set_qspi_scratch_buffer(
    kct_display_controllers *display,
    uint8_t *buffer,
    size_t capacity);

/// @brief Resets the GPIO resources captured by a display and clears its active
/// state.
/// @param display Caller-owned display object; initialise it to all-zero before
/// first use.
/// @return ESP_OK on success; otherwise an ESP-IDF error code.
esp_err_t kct_display_controllers_deinitialize(kct_display_controllers
    *display);

/// @brief Enables or disables the optional display backlight GPIO.
/// @param display Initialised display object with an optional backlight GPIO.
/// @param enabled True to drive the configured active level; false to drive the
/// inactive level.
/// @return ESP_OK on success, ESP_ERR_NOT_SUPPORTED when no backlight GPIO is
/// configured, or another ESP-IDF error.
esp_err_t kct_display_controllers_set_backlight(kct_display_controllers
    *display, bool enabled);

/// @brief Enables or disables display colour inversion on supported
/// controllers.
/// @param display Initialised display object.
/// @param invert_color_data True to enable colour inversion; false to disable
/// it.
/// @return ESP_OK on success, ESP_ERR_NOT_SUPPORTED for controllers without an
/// implemented inversion command, or another ESP-IDF error.
/// @note NV3041A and ST7796S use MIPI DCS INVON (0x21) / INVOFF (0x20).
esp_err_t kct_display_controllers_invert_color(kct_display_controllers
    *display, bool invert_color_data);

/// @brief Transmits one command byte to the selected display controller.
/// @note ST7701S uses 3-wire SPI only during initialization; runtime commands
/// return ESP_ERR_NOT_SUPPORTED.
/// @param display Caller-owned display object; initialise it to all-zero before
/// first use.
/// @param command Display-controller command byte to transmit.
/// @return ESP_OK on success; otherwise an ESP-IDF error code.
esp_err_t kct_display_controllers_write_command(kct_display_controllers
    *display, uint8_t command);

/// @brief Transmits a caller-owned byte buffer as display-controller data.
/// @param display Caller-owned display object; initialise it to all-zero before
/// first use.
/// @param data_bytes Pointer to the caller-owned byte buffer used for the
/// operation.
/// @param data_size Number of valid bytes in the supplied buffer.
/// @return ESP_OK on success; otherwise an ESP-IDF error code.
/// @note In QSPI, call kct_display_controllers_write_command before
/// kct_display_controllers_write_data;
///       after RAMWR (0x2C), data is transferred in NV3041A 0x3C pixel frames.
/// @note Long transfers periodically delay the calling task by one FreeRTOS
/// tick
///       so lower-priority idle tasks can run and service the task watchdog.
///       Call this API from task context, not from an ISR.
esp_err_t kct_display_controllers_write_data(kct_display_controllers *display,
    const uint8_t *data_bytes, size_t data_size);

/// @brief Sets an inclusive pixel-address window for subsequent display writes.
/// @note Not applicable to RGB panels; ST7701S uses esp_lcd framebuffer drawing
/// instead.
/// @param display Caller-owned display object; initialise it to all-zero before
/// first use.
/// @param x_start Inclusive first horizontal pixel coordinate.
/// @param y_start Inclusive first vertical pixel coordinate.
/// @param x_end Inclusive final horizontal pixel coordinate.
/// @param y_end Inclusive final vertical pixel coordinate.
/// @return ESP_OK on success; otherwise an ESP-IDF error code.
esp_err_t kct_display_controllers_set_address_window(
    kct_display_controllers *display,
    uint16_t x_start,
    uint16_t y_start,
    uint16_t x_end,
    uint16_t y_end);

/// @brief Writes one RGB565 pixel at the requested logical screen coordinate.
/// @param display Caller-owned display object; initialise it to all-zero before
/// first use.
/// @param x_position Horizontal pixel coordinate in the active display
/// orientation.
/// @param y_position Vertical pixel coordinate in the active display
/// orientation.
/// @param rgb565_colour Pixel or fill colour encoded as a 16-bit RGB565 value.
/// @return ESP_OK on success; otherwise an ESP-IDF error code.
esp_err_t kct_display_controllers_write_pixel(
    kct_display_controllers *display,
    uint16_t x_position,
    uint16_t y_position,
    uint16_t rgb565_colour);

/// @brief Fills an inclusive rectangular area with one RGB565 colour.
/// @param display Caller-owned display object; initialise it to all-zero before
/// first use.
/// @param x_start Inclusive first horizontal pixel coordinate.
/// @param y_start Inclusive first vertical pixel coordinate.
/// @param x_end Inclusive final horizontal pixel coordinate.
/// @param y_end Inclusive final vertical pixel coordinate.
/// @param rgb565_colour Pixel or fill colour encoded as a 16-bit RGB565 value.
/// @return ESP_OK on success; otherwise an ESP-IDF error code.
/// @note In QSPI, call kct_display_controllers_write_command before
/// kct_display_controllers_write_data;
///       after RAMWR (0x2C), data is transferred in NV3041A 0x3C pixel frames.
/// @note Long transfers periodically delay the calling task by one FreeRTOS
/// tick
///       so lower-priority idle tasks can run and service the task watchdog.
///       Call this API from task context, not from an ISR.
esp_err_t kct_display_controllers_fill_rectangle(
    kct_display_controllers *display,
    uint16_t x_start,
    uint16_t y_start,
    uint16_t x_end,
    uint16_t y_end,
    uint16_t rgb565_colour);

/// @brief Changes the display orientation and updates logical width and height.
/// @param display Caller-owned display object; initialise it to all-zero before
/// first use.
/// @param rotation Requested logical display rotation.
/// @return ESP_OK on success; otherwise an ESP-IDF error code.
esp_err_t kct_display_controllers_set_rotation(kct_display_controllers
    *display, kct_display_controllers_rotation rotation);

/// @brief Obtain the display's current logical dimensions after rotation.
/// @param display Initialised display instance.
/// @param width_pixels Receives the logical width.
/// @param height_pixels Receives the logical height.
/// @return ESP_OK or ESP_ERR_INVALID_ARG when state or outputs are invalid.
esp_err_t kct_display_controllers_get_dimensions(
    const kct_display_controllers *display,
    uint16_t *width_pixels,
    uint16_t *height_pixels);

/// @brief Draw a packed RGB565 bitmap in one inclusive display rectangle.
/// @details Pixel values are in normal host byte order. The component
/// converts them to the wire format where necessary. This works with QSPI,
/// four-wire SPI, software SPI and supported RGB framebuffer panels.
/// @note The borrowed pixel array must stay valid until this call finishes.
/// This operation is synchronous and must be called from a task, not an ISR.
/// @param display An initialised display instance.
/// @param x_start First column, inclusive.
/// @param y_start First row, inclusive.
/// @param x_end Last column, inclusive.
/// @param y_end Last row, inclusive.
/// @param pixels Borrowed tightly packed RGB565 pixels, in row order.
/// @param pixel_capacity Number of readable elements in pixels.
/// @return ESP_OK or a validation, memory or display transfer error.
esp_err_t kct_display_controllers_draw_rgb565(
    kct_display_controllers *display, uint16_t x_start, uint16_t y_start,
    uint16_t x_end, uint16_t y_end, const uint16_t *pixels,
    size_t pixel_capacity);

/// @brief Queue one hardware SPI or QSPI rectangle of already wire-ordered RGB565 bytes.
/// @details Task context; address-window setup is synchronous. The payload must be in DMA-capable
/// memory, aligned to four bytes, and its exact length must be a multiple of four and no larger
/// than the configured transport chunk. The driver may enforce stricter target alignment.
/// The caller retains the unchanged buffer and transfer descriptor until wait or cancel succeeds.
/// Other mutating display operations are rejected while pending, including teardown. No implicit
/// fallback or byte swap.
/// @note Requires KCT_DISPLAY_NATIVE_ASYNC=ON. Calls must be serialized by the logical owner.
esp_err_t kct_display_controllers_transfer_submit(kct_display_controllers *display,
    uint16_t x_start, uint16_t y_start, uint16_t x_end, uint16_t y_end,
    const uint8_t *wire_pixels, size_t wire_bytes, kct_display_controllers_transfer *transfer);

/// @brief Collect the pending transfer, using a FreeRTOS tick timeout (zero polls).
/// @details Timeout or other error retains ownership; retry collection. The timeout applies to
/// the driver wait, not mutex acquisition. ESP_OK releases the borrowed buffer.
esp_err_t kct_display_controllers_transfer_wait(kct_display_controllers *display,
    TickType_t timeout_ticks);

/// @brief Drain a pending transfer before abandoning it; does not abort hardware or undo pixels.
esp_err_t kct_display_controllers_transfer_cancel(kct_display_controllers *display,
    TickType_t timeout_ticks);

/// @brief Query outstanding ownership, not hardware busy status.
esp_err_t kct_display_controllers_transfer_is_pending(kct_display_controllers *display,
    bool *pending);

// End of file.
