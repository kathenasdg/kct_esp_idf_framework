///
/// @file kct_display_controllers.c
///
/// @brief Implements display lifecycle, drawing and locking.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

#include "esp_memory_utils.h"

#include "kct_display_controllers.h"
#include "kct_display_controllers_protocol.h"
#include "kct_display_controllers_chip.h"
#include "kct_display_controllers_qspi.h"
#include "kct_display_controllers_spi.h"

/// @brief Acquire the display's recursive task-level mutex, including nested
/// draw calls.
static esp_err_t kct_display_controllers_lock_raw(kct_display_controllers *display)
{
    if(display == NULL || display->transaction_mutex == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    return xSemaphoreTakeRecursive(display->transaction_mutex, portMAX_DELAY)
        == pdTRUE ? ESP_OK : ESP_ERR_TIMEOUT;
}

static esp_err_t kct_display_controllers_lock(kct_display_controllers *display)
{
    esp_err_t result = kct_display_controllers_lock_raw(display);
    if(result == ESP_OK && display->async_transfer != NULL) {
        xSemaphoreGiveRecursive(display->transaction_mutex);
        return ESP_ERR_INVALID_STATE;
    }
    return result;
}

/// @brief Release the display transaction mutex and return the operation's
/// result.
static esp_err_t kct_display_controllers_unlock(kct_display_controllers
    *display, esp_err_t result)
{
    xSemaphoreGiveRecursive(display->transaction_mutex);
    return result;
}

/// @brief Acquire exclusive direct access to the driver-owned RGB framebuffer.
esp_err_t kct_display_controllers_rgb_acquire_framebuffer(
    kct_display_controllers *display, uint16_t **pixels, size_t *bytes)
{
    if(pixels == NULL || bytes == NULL) return ESP_ERR_INVALID_ARG;
    *pixels = NULL;
    *bytes = 0u;
    if(display == NULL || !display->initialized) return ESP_ERR_INVALID_STATE;
    esp_err_t result = kct_display_controllers_lock(display);
    if(result != ESP_OK) return result;
    if(display->configuration.bus != KCT_DISPLAY_CONTROLLERS_BUS_RGB ||
        display->configuration.rotation !=
            KCT_DISPLAY_CONTROLLERS_ROTATION_ZERO ||
        display->active_width_pixels !=
            display->configuration.panel_width_pixels ||
        display->active_height_pixels !=
            display->configuration.panel_height_pixels) {
        result = ESP_ERR_NOT_SUPPORTED;
    } else if(!display->initialized || display->rgb_panel == NULL ||
        display->rgb_framebuffer == NULL || display->rgb_framebuffer_leased ||
        display->active_width_pixels == 0u ||
        display->active_height_pixels == 0u) {
        result = ESP_ERR_INVALID_STATE;
    } else if((size_t)display->active_width_pixels > SIZE_MAX /
        sizeof(uint16_t) / display->active_height_pixels) {
        result = ESP_ERR_INVALID_SIZE;
    } else {
        *pixels = display->rgb_framebuffer;
        *bytes = (size_t)display->active_width_pixels *
            display->active_height_pixels * sizeof(uint16_t);
        display->rgb_framebuffer_leased = true;
    }
    return kct_display_controllers_unlock(display, result);
}

/// @brief Commit dirty scanout rows without copying pixel data.
esp_err_t kct_display_controllers_rgb_flush_framebuffer(
    kct_display_controllers *display, const uint16_t *pixels,
    uint16_t x_start, uint16_t y_start, uint16_t x_end, uint16_t y_end)
{
    if(display == NULL || !display->initialized) return ESP_ERR_INVALID_STATE;
    esp_err_t result = kct_display_controllers_lock(display);
    if(result != ESP_OK) return result;
    if(!display->rgb_framebuffer_leased || display->rgb_panel == NULL ||
        !display->initialized) {
        result = ESP_ERR_INVALID_STATE;
    } else if(pixels == NULL || pixels != display->rgb_framebuffer ||
        x_start > x_end || y_start > y_end ||
        x_end >= display->active_width_pixels ||
        y_end >= display->active_height_pixels) {
        result = ESP_ERR_INVALID_ARG;
    } else {
        result = esp_lcd_panel_draw_bitmap(display->rgb_panel,
            x_start, y_start, (int)x_end + 1, (int)y_end + 1, pixels);
    }
    return kct_display_controllers_unlock(display, result);
}

/// @brief Release the exclusive lease, leaving memory under driver ownership.
esp_err_t kct_display_controllers_rgb_release_framebuffer(
    kct_display_controllers *display, const uint16_t *pixels)
{
    if(display == NULL || !display->initialized) return ESP_ERR_INVALID_STATE;
    esp_err_t result = kct_display_controllers_lock(display);
    if(result != ESP_OK) return result;
    if(!display->rgb_framebuffer_leased) {
        result = ESP_ERR_INVALID_STATE;
    } else if(pixels == NULL || pixels != display->rgb_framebuffer) {
        result = ESP_ERR_INVALID_ARG;
    } else {
        display->rgb_framebuffer_leased = false;
    }
    return kct_display_controllers_unlock(display, result);
}

/// @brief Validate controller eligibility, bus wiring, panel data and startup.
/// @details Shared by standalone and combined display initialisation. No
/// hardware resources are acquired and no configuration fields are changed.
/// @param configuration Display settings to validate.
/// @return ESP_OK for supported and valid settings; otherwise an ESP-IDF error.
esp_err_t kct_display_controllers_validate_configuration(
    const kct_display_controllers_configuration *configuration)
{
    if(configuration == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    // Controller-specific bus eligibility is checked before GPIO access.
    esp_err_t controller_result =
        kct_display_controllers_chip_validate_configuration(configuration);
    if(controller_result != ESP_OK) {
        return controller_result;
    }

    if(!kct_display_controllers_protocol_validate_pins(configuration) ||
        configuration->panel_width_pixels == 0u ||
        configuration->panel_height_pixels == 0u ||
        configuration->rotation < KCT_DISPLAY_CONTROLLERS_ROTATION_ZERO ||
        configuration->rotation >
            KCT_DISPLAY_CONTROLLERS_ROTATION_TWO_HUNDRED_SEVENTY ||
        (configuration->initialization_command_count > 0u &&
         configuration->initialization_commands == NULL)) {
        return ESP_ERR_INVALID_ARG;
    }

    // Validate each borrowed payload before any hardware is acquired.
    // ST7262 additionally requires one byte per seven-bit register address.
    for(size_t command_index = 0u;
        command_index < configuration->initialization_command_count;
        command_index++) {
        const kct_display_controllers_initialization_command *command =
            &configuration->initialization_commands[command_index];
        if((command->data_size > 0u && command->data_bytes == NULL) ||
            (configuration->controller ==
                KCT_DISPLAY_CONTROLLERS_CONTROLLER_ST7262 &&
             (command->command > 0x7Fu || command->data_size != 1u))) {
            return ESP_ERR_INVALID_ARG;
        }
    }

    return ESP_OK;
}

/// @brief Initialise a display and run either a supplied or built-in command
/// table.
/// @param display Caller-owned, zero-initialised display object.
/// @param configuration Configuration copied into the display object.
/// @return ESP_OK on success, otherwise an argument, GPIO, or controller error.
/// @note The caller must keep the command table and each data buffer alive
/// until this function returns. The pointers are cleared before returning.
esp_err_t kct_display_controllers_initialize(
    kct_display_controllers *display,
    const kct_display_controllers_configuration *configuration)
{

    if(display == NULL || configuration == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if(display->configuration_captured || display->initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    esp_err_t validation_result =
        kct_display_controllers_validate_configuration(configuration);
    if(validation_result != ESP_OK) {
        return validation_result;
    }

    memset(display, 0, sizeof(*display));
    display->configuration = *configuration;
    display->transaction_mutex = xSemaphoreCreateRecursiveMutex();
    if(display->transaction_mutex == NULL) {
        memset(display, 0, sizeof(*display));
        return ESP_ERR_NO_MEM;
    }

    display->configuration_captured = true;
    display->active_width_pixels = configuration->panel_width_pixels;
    display->active_height_pixels = configuration->panel_height_pixels;
    if(configuration->rotation == KCT_DISPLAY_CONTROLLERS_ROTATION_NINETY ||
        configuration->rotation ==
            KCT_DISPLAY_CONTROLLERS_ROTATION_TWO_HUNDRED_SEVENTY) {
        display->active_width_pixels = configuration->panel_height_pixels;
        display->active_height_pixels = configuration->panel_width_pixels;
    }

    esp_err_t operation_result =
        kct_display_controllers_protocol_initialize(display);
    if(operation_result != ESP_OK) {
        kct_display_controllers_deinitialize(display);
        return operation_result;
    }

    if(configuration->reset_gpio_number >= 0) {
        operation_result = gpio_set_level(configuration->reset_gpio_number, 0);
        if(operation_result == ESP_OK) {
            kct_display_controllers_protocol_delay(20u);
            operation_result = gpio_set_level(configuration->reset_gpio_number,
                1);
        }

        if(operation_result != ESP_OK) {
            kct_display_controllers_deinitialize(display);
            return operation_result;
        }
        kct_display_controllers_protocol_delay(120u);
    }

    // ST7262 register writes require 100 ms after power-on or reset.
    // An explicit reset already incurred a 120 ms recovery delay above.
    if(configuration->controller == KCT_DISPLAY_CONTROLLERS_CONTROLLER_ST7262 &&
       configuration->reset_gpio_number == GPIO_NUM_NC) {
        kct_display_controllers_protocol_delay(100u);
    }

    // The bus is ready. Only now may chip startup commands access it.
    // A failed chip setup still follows the common teardown path below.
    display->initialized = true;
    operation_result = kct_display_controllers_chip_initialize(display);

    /// The caller owns these borrowed pointers; retain no copy after
    /// initialisation.
    display->configuration.initialization_commands = NULL;
    display->configuration.initialization_command_count = 0u;

    if(operation_result == ESP_OK && configuration->color_inversion_enabled) {
        operation_result = kct_display_controllers_invert_color(display, true);
    }

    // RGB pixel scanout starts only after the serial control sequence.
    if(operation_result == ESP_OK && configuration->bus ==
        KCT_DISPLAY_CONTROLLERS_BUS_RGB) {
        operation_result = kct_display_controllers_rgb_start(display);
    }

    // The panel driver has copied the RGB signals and timings it needs.
    // Do not retain a pointer to the caller's temporary configuration.
    display->configuration.rgb = NULL;

    if(operation_result != ESP_OK) {
        kct_display_controllers_deinitialize(display);
    }

    return operation_result;
}

/// @brief Drives the configured backlight to its active or inactive level.
/// @param display Initialised display instance.
/// @param enabled True to enable the backlight; false to disable it.
/// @return ESP_OK on success or an ESP-IDF error code.
esp_err_t kct_display_controllers_set_backlight(kct_display_controllers
    *display, bool enabled)
{
    if(display == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if(!display->initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    if(!display->configuration.backlight_gpio_configured) {
        return ESP_ERR_NOT_SUPPORTED;
    }

    esp_err_t operation_result = kct_display_controllers_lock(display);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    uint32_t output_level = enabled ?
        display->configuration.backlight_active_level
        : (1u - display->configuration.backlight_active_level);
    operation_result = gpio_set_level(
        display->configuration.backlight_gpio_number, output_level);
    if(operation_result == ESP_OK) {
        display->backlight_enabled = enabled;
    }

    return kct_display_controllers_unlock(display, operation_result);
}

/// @brief Controls NV3041A display colour inversion using MIPI DCS commands.
/// @param display Initialised display instance.
/// @param invert_color_data True to send INVON; false to send INVOFF.
/// @return ESP_OK on success, ESP_ERR_NOT_SUPPORTED for an unimplemented
/// controller, or a GPIO error.
esp_err_t kct_display_controllers_invert_color(kct_display_controllers
    *display, bool invert_color_data)
{
    uint8_t command;

    if(display == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if(!display->initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    if(display->configuration.controller !=
        KCT_DISPLAY_CONTROLLERS_CONTROLLER_NV3041A &&
        display->configuration.controller !=
            KCT_DISPLAY_CONTROLLERS_CONTROLLER_ST7701S &&
        display->configuration.controller !=
            KCT_DISPLAY_CONTROLLERS_CONTROLLER_ST7796S) {
        return ESP_ERR_NOT_SUPPORTED;
    }

    if(display->configuration.bus == KCT_DISPLAY_CONTROLLERS_BUS_RGB &&
        display->rgb_panel != NULL) {
        // Init SPI GPIOs may be multiplexed with RGB.
        return ESP_ERR_NOT_SUPPORTED;
    }

    {
        esp_err_t operation_result = kct_display_controllers_lock(display);
        if(operation_result != ESP_OK) {
            return operation_result;
        }

        // NV3041A implements MIPI DCS INVON/INVOFF.
        command = invert_color_data ? 0x21u : 0x20u;
        operation_result =
            kct_display_controllers_protocol_write_command(display, command,
                NULL, 0u);

        return kct_display_controllers_unlock(display, operation_result);
    }
}

/// @brief Use two reusable QSPI DMA buffers while graphics are active.
/// @details Leave the existing synchronous path in place if enabling fails.
/// The display's recursive mutex excludes drawing during this change.
esp_err_t kct_display_controllers_set_fast_qspi_transfers(
    kct_display_controllers *display, bool enabled)
{
    if(display == NULL || !display->initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    if(display->configuration.bus != KCT_DISPLAY_CONTROLLERS_BUS_QSPI) {
        return ESP_ERR_NOT_SUPPORTED;
    }
    esp_err_t result = kct_display_controllers_lock(display);
    if(result != ESP_OK) return result;
    if(enabled) {
        result = kct_display_controllers_qspi_prepare_fast_buffers(display);
    } else {
        kct_display_controllers_qspi_release_fast_buffers(display);
    }
    return kct_display_controllers_unlock(display, result);
}

/// @brief Borrow a reusable DMA buffer instead of allocating one per stream.
/// @details The mutex excludes concurrent drawing while the pointer changes.
/// The caller must allocate and retain the memory for the documented lifetime.
esp_err_t kct_display_controllers_set_qspi_scratch_buffer(
    kct_display_controllers *display,
    uint8_t *buffer,
    size_t capacity)
{
    if(display == NULL || !display->initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    if(display->configuration.bus != KCT_DISPLAY_CONTROLLERS_BUS_QSPI) {
        return ESP_ERR_NOT_SUPPORTED;
    }

    // A borrowed pointer must be DMA-capable; the SPI driver must never be
    // given a caller's ordinary or external-only memory as a DMA buffer.
    if(buffer != NULL &&
        (capacity < 512u || !esp_ptr_dma_capable(buffer))) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t result = kct_display_controllers_lock(display);
    if(result != ESP_OK) {
        return result;
    }

    display->qspi_scratch_buffer = buffer;
    if(buffer != NULL) {
        // Borrowed scratch takes precedence, so return unused DMA memory.
        kct_display_controllers_qspi_release_fast_buffers(display);
    } else {
        // Restoring the automatic path is best effort under memory pressure.
        (void)kct_display_controllers_qspi_prepare_fast_buffers(display);
    }
    return kct_display_controllers_unlock(display, ESP_OK);
}

/// @brief Deinitialise a display and reset all GPIO pins configured by it.
/// @param display Display object to release; may be a zero-initialised object.
/// @return The first GPIO reset error, or ESP_OK.
esp_err_t kct_display_controllers_deinitialize(kct_display_controllers *display)
{

    if(display == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if(!display->configuration_captured) {
        return ESP_OK;
    }

    esp_err_t operation_result = kct_display_controllers_lock(display);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    if(display->rgb_framebuffer_leased) {
        return kct_display_controllers_unlock(display, ESP_ERR_INVALID_STATE);
    }
    display->initialized = false;
    operation_result = kct_display_controllers_protocol_deinitialize(display);
    if(operation_result == ESP_OK) {
        display->configuration.initialization_commands = NULL;
        display->configuration.initialization_command_count = 0u;
        display->configuration_captured = false;
        if(display->configuration.bus == KCT_DISPLAY_CONTROLLERS_BUS_RGB) {
            display->rgb_framebuffer = NULL;
        } else {
            display->qspi_scratch_buffer = NULL;
        }
        display->backlight_enabled = false;
    }

    operation_result = kct_display_controllers_unlock(display,
        operation_result);
    if(operation_result == ESP_OK) {
        vSemaphoreDelete(display->transaction_mutex);
        display->transaction_mutex = NULL;
    }

    return operation_result;
}

/// @brief Send a command byte to an initialised display.
/// @param display Initialised display instance.
/// @param command Controller command byte.
/// @return ESP_OK or the first GPIO operation error.
static esp_err_t kct_display_controllers_write_command_locked(
    kct_display_controllers *display, uint8_t command)
{
    esp_err_t result = display->configuration.bus ==
        KCT_DISPLAY_CONTROLLERS_BUS_RGB
        ? ESP_ERR_NOT_SUPPORTED :
            kct_display_controllers_protocol_write_command(display, command,
                NULL, 0u);
    if(result == ESP_OK && display->configuration.bus ==
        KCT_DISPLAY_CONTROLLERS_BUS_QSPI) {
        display->qspi_last_command = command;
        display->qspi_command_issued = true;
    }

    return result;
}

esp_err_t kct_display_controllers_write_command(kct_display_controllers
    *display, uint8_t command)
{
    if(display == NULL || !display->initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    esp_err_t result = kct_display_controllers_lock(display);
    if(result != ESP_OK) {
        return result;
    }

    result = kct_display_controllers_write_command_locked(display, command);
    return kct_display_controllers_unlock(display, result);
}

/// @brief Send raw data bytes to an initialised display.
/// @param display Initialised display instance.
/// @param data_bytes Borrowed data buffer.
/// @param data_size Number of bytes to transmit.
/// @return ESP_OK or the first GPIO operation error.
esp_err_t kct_display_controllers_write_data(kct_display_controllers *display,
    const uint8_t *data_bytes, size_t data_size)
{

    if(display == NULL || !display->initialized || (data_size > 0u &&
        data_bytes == NULL)) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t operation_result = kct_display_controllers_lock(display);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    operation_result = kct_display_controllers_protocol_write_data(display,
        data_bytes, data_size);
    return kct_display_controllers_unlock(display, operation_result);
}

/// @brief Set the inclusive column and row address window.
/// @param display Initialised display instance.
/// @param x_start Inclusive first column.
/// @param y_start Inclusive first row.
/// @param x_end Inclusive final column.
/// @param y_end Inclusive final row.
/// @return ESP_OK or an argument/GPIO operation error.
static esp_err_t kct_display_controllers_set_address_window_locked(
    kct_display_controllers *display, uint16_t x_start, uint16_t y_start,
    uint16_t x_end, uint16_t y_end)
{
    uint8_t address_bytes[4];
    esp_err_t operation_result;
    address_bytes[0] = (x_start >> 8u);
    address_bytes[1] = x_start;
    address_bytes[2] = (x_end >> 8u);
    address_bytes[3] = x_end;
    operation_result = kct_display_controllers_protocol_write_command(
        display,
        0x2Au,
        address_bytes,
        sizeof(address_bytes));

    if(operation_result != ESP_OK) {
        return operation_result;
    }

    address_bytes[0] = (y_start >> 8u);
    address_bytes[1] = y_start;
    address_bytes[2] = (y_end >> 8u);
    address_bytes[3] = y_end;
    operation_result = kct_display_controllers_protocol_write_command(
        display, 0x2Bu, address_bytes, sizeof(address_bytes));

    return operation_result;
}

esp_err_t kct_display_controllers_set_address_window(
    kct_display_controllers *display,
    uint16_t x_start,
    uint16_t y_start,
    uint16_t x_end,
    uint16_t y_end)
{
    if(display == NULL || !display->initialized ||
        x_start > x_end || y_start > y_end ||
        x_end >= display->active_width_pixels || y_end >=
            display->active_height_pixels) {
        return ESP_ERR_INVALID_ARG;
    }

    if(display->configuration.bus == KCT_DISPLAY_CONTROLLERS_BUS_RGB) {
        return ESP_ERR_NOT_SUPPORTED;
    }

    esp_err_t operation_result = kct_display_controllers_lock(display);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    operation_result = kct_display_controllers_set_address_window_locked(
        display, x_start, y_start, x_end, y_end);
    return kct_display_controllers_unlock(display, operation_result);
}

/// @brief Write one RGB565 pixel to the display.
/// @param display Initialised display instance.
/// @param x_position Pixel column.
/// @param y_position Pixel row.
/// @param rgb565_colour Pixel colour in RGB565 format.
/// @return ESP_OK or an argument/GPIO operation error.
esp_err_t kct_display_controllers_write_pixel(
    kct_display_controllers *display,
    uint16_t x_position,
    uint16_t y_position,
    uint16_t rgb565_colour)
{
    uint8_t colour_bytes[2];

    if(display == NULL || !display->initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    esp_err_t operation_result = kct_display_controllers_lock(display);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    if(display->rgb_framebuffer_leased) {
        return kct_display_controllers_unlock(display, ESP_ERR_INVALID_STATE);
    }

    if(display->configuration.bus == KCT_DISPLAY_CONTROLLERS_BUS_RGB) {
        operation_result = kct_display_controllers_rgb_write_pixel(display,
            x_position,
                                                             y_position,
                        rgb565_colour);
        return kct_display_controllers_unlock(display, operation_result);
    }

    if(x_position >= display->active_width_pixels ||
        y_position >= display->active_height_pixels) {
        return kct_display_controllers_unlock(display, ESP_ERR_INVALID_ARG);
    }
    operation_result = kct_display_controllers_set_address_window_locked(
        display, x_position, y_position, x_position, y_position);
    if(operation_result == ESP_OK) {
        operation_result = kct_display_controllers_write_command_locked(
            display, 0x2Cu);
    }

    if(operation_result == ESP_OK) {
        colour_bytes[0] = (rgb565_colour >> 8u);
        colour_bytes[1] = rgb565_colour;
        operation_result = kct_display_controllers_protocol_write_data(display,
            colour_bytes, sizeof(colour_bytes));
    }

    return kct_display_controllers_unlock(display, operation_result);
}

/// @brief Fill an inclusive rectangle using a single address-window
/// transaction.
/// @param display Initialised display instance.
/// @param x_start Inclusive first column.
/// @param y_start Inclusive first row.
/// @param x_end Inclusive final column.
/// @param y_end Inclusive final row.
/// @param rgb565_colour Fill colour in RGB565 format.
/// @return ESP_OK or an argument/GPIO operation error.
esp_err_t kct_display_controllers_fill_rectangle(
    kct_display_controllers *display,
    uint16_t x_start,
    uint16_t y_start,
    uint16_t x_end,
    uint16_t y_end,
    uint16_t rgb565_colour)
{
    if(display == NULL || !display->initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    esp_err_t operation_result = kct_display_controllers_lock(display);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    if(display->rgb_framebuffer_leased) {
        return kct_display_controllers_unlock(display, ESP_ERR_INVALID_STATE);
    }

    if(display->configuration.bus == KCT_DISPLAY_CONTROLLERS_BUS_RGB) {
        operation_result = kct_display_controllers_rgb_fill_rectangle(display,
            x_start, y_start,
                                                     x_end, y_end,
                        rgb565_colour);
        return kct_display_controllers_unlock(display, operation_result);
    }

    if(x_start > x_end || y_start > y_end ||
        x_end >= display->active_width_pixels ||
        y_end >= display->active_height_pixels) {
        return kct_display_controllers_unlock(display, ESP_ERR_INVALID_ARG);
    }
    operation_result = kct_display_controllers_set_address_window_locked(
        display, x_start, y_start, x_end, y_end);
    if(operation_result == ESP_OK) {
        operation_result = kct_display_controllers_write_command_locked(
            display, 0x2Cu);
    }

    if(operation_result != ESP_OK) {
        return kct_display_controllers_unlock(display, operation_result);
    }

    uint32_t pixel_count =
        (x_end - x_start + 1u) *
        (y_end - y_start + 1u);
    operation_result = kct_display_controllers_protocol_fill(display,
        rgb565_colour, pixel_count);
    return kct_display_controllers_unlock(display, operation_result);
}

/// @brief Change display rotation and update the active logical dimensions.
/// @param display Initialised display instance.
/// @param rotation New logical rotation.
/// @return ESP_OK, ESP_ERR_NOT_SUPPORTED, or a GPIO/argument error.
esp_err_t kct_display_controllers_set_rotation(kct_display_controllers
    *display, kct_display_controllers_rotation rotation)
{
    if(display == NULL || !display->initialized ||
        rotation < KCT_DISPLAY_CONTROLLERS_ROTATION_ZERO ||
        rotation > KCT_DISPLAY_CONTROLLERS_ROTATION_TWO_HUNDRED_SEVENTY) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t operation_result = kct_display_controllers_lock(display);
    if(operation_result != ESP_OK) {
        return operation_result;
    }
    if(display->rgb_framebuffer_leased) {
        return kct_display_controllers_unlock(display, ESP_ERR_INVALID_STATE);
    }

    operation_result = kct_display_controllers_chip_set_rotation(display,
        rotation);
    if(operation_result != ESP_OK) {
        return kct_display_controllers_unlock(display, operation_result);
    }

    display->configuration.rotation = rotation;
    if(rotation == KCT_DISPLAY_CONTROLLERS_ROTATION_NINETY ||
        rotation == KCT_DISPLAY_CONTROLLERS_ROTATION_TWO_HUNDRED_SEVENTY) {
        display->active_width_pixels =
            display->configuration.panel_height_pixels;
        display->active_height_pixels =
            display->configuration.panel_width_pixels;
    } else {
        display->active_width_pixels =
            display->configuration.panel_width_pixels;
        display->active_height_pixels =
            display->configuration.panel_height_pixels;
    }

    return kct_display_controllers_unlock(display, ESP_OK);
}

/// @brief Read the display geometry from its current rotation without
/// allocating.
esp_err_t kct_display_controllers_get_dimensions(
    const kct_display_controllers *display,
    uint16_t *width_pixels,
    uint16_t *height_pixels)
{
    if(display == NULL || !display->initialized ||
        width_pixels == NULL || height_pixels == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    *width_pixels = display->active_width_pixels;
    *height_pixels = display->active_height_pixels;

    return ESP_OK;
}

/// @brief Draw a packed RGB565 bitmap without leaving an incomplete window.
/// @details Check all sizes before configuring the display. Hold the display
/// lock for the complete operation so two tasks cannot interleave pixels.
esp_err_t kct_display_controllers_draw_rgb565(
    kct_display_controllers *display, uint16_t x_start, uint16_t y_start,
    uint16_t x_end, uint16_t y_end, const uint16_t *pixels,
    size_t pixel_capacity)
{
    if(display == NULL || !display->initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    if(pixels == NULL || x_start > x_end || y_start > y_end ||
        x_end >= display->active_width_pixels ||
        y_end >= display->active_height_pixels) {
        return ESP_ERR_INVALID_ARG;
    }

    // Use size_t before multiplying; a caller must never be able to make
    // a short buffer appear valid through integer overflow.
    const size_t width = (size_t)x_end - x_start + 1u;
    const size_t height = (size_t)y_end - y_start + 1u;
    if(height > SIZE_MAX / width) {
        return ESP_ERR_INVALID_SIZE;
    }
    const size_t count = width * height;
    if(count > pixel_capacity) {
        return ESP_ERR_INVALID_SIZE;
    }

    esp_err_t result = kct_display_controllers_lock(display);
    if(result != ESP_OK) {
        return result;
    }

    if(display->rgb_framebuffer_leased) {
        return kct_display_controllers_unlock(display, ESP_ERR_INVALID_STATE);
    }

    if(display->configuration.bus == KCT_DISPLAY_CONTROLLERS_BUS_RGB) {
        if(display->rgb_panel == NULL || display->rgb_framebuffer == NULL) {
            result = ESP_ERR_INVALID_STATE;
        } else {
            // RGB panels copy this packed image to their framebuffer.
            // Their end coordinates are exclusive, unlike the KCT API.
            result = esp_lcd_panel_draw_bitmap(display->rgb_panel,
                x_start, y_start, (int)x_end + 1, (int)y_end + 1,
                pixels);
        }
        return kct_display_controllers_unlock(display, result);
    }

    result = kct_display_controllers_set_address_window_locked(display,
        x_start, y_start, x_end, y_end);
    if(result == ESP_OK) {
        result = kct_display_controllers_write_command_locked(display, 0x2Cu);
    }
    if(result != ESP_OK) {
        return kct_display_controllers_unlock(display, result);
    }

    if(display->configuration.bus == KCT_DISPLAY_CONTROLLERS_BUS_QSPI) {
        // QSPI requires one continuous pixel stream and one CS window.
        result = kct_display_controllers_qspi_write_rgb565(display, pixels,
            count);
    } else if(display->configuration.bus ==
        KCT_DISPLAY_CONTROLLERS_BUS_HARDWARE_SPI) {
        result = kct_display_controllers_spi_write_rgb565(display, pixels,
            count);
    } else {
        // Serial display controllers expect network-order RGB565 bytes.
        // A short stack block avoids heap use and respects buffer ownership.
        uint8_t wire_pixels[256] = {0};
        size_t offset = 0u;
        while(offset < count && result == ESP_OK) {
            size_t chunk = count - offset;
            if(chunk > sizeof(wire_pixels) / 2u) {
                chunk = sizeof(wire_pixels) / 2u;
            }
            for(size_t i = 0u; i < chunk; i++) {
                const uint16_t colour = pixels[offset + i];
                wire_pixels[2u * i] = (uint8_t)(colour >> 8u);
                wire_pixels[2u * i + 1u] = (uint8_t)colour;
            }
            result = kct_display_controllers_protocol_write_data(display,
                wire_pixels, chunk * 2u);
            offset += chunk;
        }
    }

    return kct_display_controllers_unlock(display, result);
}

esp_err_t kct_display_controllers_transfer_submit(kct_display_controllers *display,
    uint16_t x_start, uint16_t y_start, uint16_t x_end, uint16_t y_end,
    const uint8_t *wire_pixels, size_t wire_bytes, kct_display_controllers_transfer *transfer)
{
    if(display == NULL || !display->initialized) return ESP_ERR_INVALID_STATE;
    esp_err_t result = kct_display_controllers_lock(display);
    if(result != ESP_OK) return result;
    const bool qspi = display->configuration.bus == KCT_DISPLAY_CONTROLLERS_BUS_QSPI;
    if(!qspi && display->configuration.bus != KCT_DISPLAY_CONTROLLERS_BUS_HARDWARE_SPI) {
        return kct_display_controllers_unlock(display, ESP_ERR_NOT_SUPPORTED);
    }
    if(transfer == NULL || wire_pixels == NULL || x_start > x_end || y_start > y_end ||
        x_end >= display->active_width_pixels || y_end >= display->active_height_pixels) {
        return kct_display_controllers_unlock(display, ESP_ERR_INVALID_ARG);
    }
    size_t count;
    size_t bytes;
    if(__builtin_mul_overflow((size_t)x_end - x_start + 1u,
        (size_t)y_end - y_start + 1u, &count) ||
        __builtin_mul_overflow(count, (size_t)2u, &bytes) || bytes != wire_bytes) {
        return kct_display_controllers_unlock(display, ESP_ERR_INVALID_SIZE);
    }
    result = qspi ?
        kct_display_controllers_qspi_async_validate(display, wire_pixels, wire_bytes) :
        kct_display_controllers_spi_async_validate(display, wire_pixels, wire_bytes);
    if(result == ESP_OK) {
        // Invalidate the raw-data stream before changing the address window.
        display->qspi_command_issued = false;
        result = kct_display_controllers_set_address_window_locked(display,
            x_start, y_start, x_end, y_end);
    }
    if(result == ESP_OK) {
        result = kct_display_controllers_write_command_locked(display, 0x2Cu);
        display->qspi_command_issued = false;
    }
    if(result == ESP_OK) {
        result = qspi ?
            kct_display_controllers_qspi_async_submit(display, wire_pixels, wire_bytes, transfer) :
            kct_display_controllers_spi_async_submit(display, wire_pixels, wire_bytes, transfer);
    }
    return kct_display_controllers_unlock(display, result);
}

esp_err_t kct_display_controllers_transfer_wait(kct_display_controllers *display,
    TickType_t timeout_ticks)
{
    esp_err_t result = kct_display_controllers_lock_raw(display);
    if(result != ESP_OK) return result;
    if(display->async_transfer == NULL) {
        result = ESP_ERR_INVALID_STATE;
    } else if(display->configuration.bus == KCT_DISPLAY_CONTROLLERS_BUS_HARDWARE_SPI) {
        result = kct_display_controllers_spi_async_wait(display, timeout_ticks);
    } else {
        result = kct_display_controllers_qspi_async_wait(display, timeout_ticks);
    }
    return kct_display_controllers_unlock(display, result);
}

esp_err_t kct_display_controllers_transfer_cancel(kct_display_controllers *display,
    TickType_t timeout_ticks)
{
    return kct_display_controllers_transfer_wait(display, timeout_ticks);
}

esp_err_t kct_display_controllers_transfer_is_pending(kct_display_controllers *display,
    bool *pending)
{
    if(pending == NULL) return ESP_ERR_INVALID_ARG;
    esp_err_t result = kct_display_controllers_lock_raw(display);
    if(result != ESP_OK) return result;
    *pending = display->async_transfer != NULL;
    return kct_display_controllers_unlock(display, ESP_OK);
}

// End of file.
