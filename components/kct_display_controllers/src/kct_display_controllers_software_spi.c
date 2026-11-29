///
/// @file kct_display_controllers_software_spi.c
///
/// @brief Software SPI protocol with bounded synchronous transfers.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///
#include "kct_display_controllers_software_spi.h"

#include "freertos/task.h"
#include "esp_rom_sys.h"

enum { KCT_DISPLAY_CONTROLLERS_COOPERATIVE_YIELD_INTERVAL = 1024 };

/// @brief Yield to the scheduler periodically during long synchronous
/// transfers.
/// @param completed_units Number of pixels or bytes completed by the current
/// transfer.
static void kct_display_controllers_software_spi_cooperative_yield(
        size_t completed_units)
{
    if(completed_units > 0u &&
        (completed_units % KCT_DISPLAY_CONTROLLERS_COOPERATIVE_YIELD_INTERVAL)
            == 0u) {
        // Allow the idle tasks to run and service the task watchdog.
        vTaskDelay(1u);
    }
}

/// @brief Transmit one byte using the configured software-SPI GPIO pins.
/// @param display Initialised display instance.
/// @param data_byte Byte to transmit, most-significant bit first.
/// @return ESP_OK on success, otherwise the first GPIO operation error.
static esp_err_t kct_display_controllers_software_spi_write_byte(
        kct_display_controllers
    *display, uint8_t data_byte)
{
    uint32_t half_period =
        display->configuration.clock_half_period_microseconds;
    esp_err_t operation_result;

    for(uint8_t bit_position = 0u; bit_position < 8u; bit_position++) {
        bool bit_value = (data_byte & (0x80u >> bit_position)) != 0u;

        operation_result =
            gpio_set_level(display->configuration.clock_gpio_number, 0);
        if(operation_result != ESP_OK) {
            return operation_result;
        }

        operation_result = gpio_set_level(
            display->configuration.data_gpio_number,
            bit_value ? 1 : 0);
        if(operation_result != ESP_OK) {
            return operation_result;
        }

        if(half_period > 0u) {
            esp_rom_delay_us(half_period);
        }

        operation_result =
            gpio_set_level(display->configuration.clock_gpio_number, 1);
        if(operation_result != ESP_OK) {
            return operation_result;
        }

        if(half_period > 0u) {
            esp_rom_delay_us(half_period);
        }
    }

    return ESP_OK;
}

/// @brief Send a software-SPI command and data under one CS assertion.
esp_err_t kct_display_controllers_software_spi_write_command(
    kct_display_controllers *display, uint8_t command,
    const uint8_t *data_bytes, size_t data_size)
{
    if(display == NULL || (data_size > 0u && data_bytes == NULL)) {
        return ESP_ERR_INVALID_ARG;
    }
    // Keep command and optional data in the same chip-select window;
    // always raise chip select even if a later GPIO operation fails.
    esp_err_t operation_result =
        gpio_set_level(display->configuration.chip_select_gpio_number, 0);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    operation_result =
        gpio_set_level(display->configuration.data_command_gpio_number, 0);
    if(operation_result == ESP_OK) {
        operation_result =
            kct_display_controllers_software_spi_write_byte(display, command);
    }

    if(operation_result == ESP_OK && data_size > 0u) {
        operation_result =
            gpio_set_level(display->configuration.data_command_gpio_number, 1);
        for(size_t byte_index = 0u; operation_result == ESP_OK &&
            byte_index < data_size; byte_index++) {
            operation_result =
                kct_display_controllers_software_spi_write_byte(display,
                data_bytes[byte_index]);
            kct_display_controllers_software_spi_cooperative_yield(byte_index +
                1u);
        }
    }

    esp_err_t release_result =
        gpio_set_level(display->configuration.chip_select_gpio_number, 1);

    return operation_result == ESP_OK ? release_result : operation_result;
}

/// @brief Write raw data after the selected software-SPI command.
esp_err_t kct_display_controllers_software_spi_write_data(
    kct_display_controllers *display, const uint8_t *data_bytes,
    size_t data_size)
{
    if(display == NULL || (data_size > 0u && data_bytes == NULL)) {
        return ESP_ERR_INVALID_ARG;
    }
    esp_err_t operation_result;
    operation_result =
        gpio_set_level(display->configuration.chip_select_gpio_number, 0);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    operation_result =
        gpio_set_level(display->configuration.data_command_gpio_number, 1);
    for(size_t byte_index = 0u; operation_result == ESP_OK &&
        byte_index < data_size; byte_index++) {
        operation_result =
            kct_display_controllers_software_spi_write_byte(display,
            data_bytes[byte_index]);
        kct_display_controllers_software_spi_cooperative_yield(byte_index + 1u);
    }

    esp_err_t release_result =
        gpio_set_level(display->configuration.chip_select_gpio_number, 1);

    return operation_result == ESP_OK ? release_result : operation_result;
}

/// @brief Fill the software-SPI pixel stream with a repeated RGB565 value.
esp_err_t kct_display_controllers_software_spi_fill(
    kct_display_controllers *display, uint16_t rgb565_colour,
    uint32_t pixel_count)
{
    if(display == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    const uint8_t colour_bytes[2] = {
        (uint8_t)(rgb565_colour >> 8u), (uint8_t)rgb565_colour
    };
    esp_err_t operation_result;
    operation_result =
        gpio_set_level(display->configuration.chip_select_gpio_number, 0);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    operation_result =
        gpio_set_level(display->configuration.data_command_gpio_number, 1);
    for(uint32_t pixel_index = 0u; operation_result == ESP_OK &&
        pixel_index < pixel_count; pixel_index++) {
        operation_result =
            kct_display_controllers_software_spi_write_byte(display,
            colour_bytes[0]);
        if(operation_result == ESP_OK) {
            operation_result =
                kct_display_controllers_software_spi_write_byte(display,
                colour_bytes[1]);
        }
        kct_display_controllers_software_spi_cooperative_yield(pixel_index +
            1u);
    }

    {
        esp_err_t release_result =
            gpio_set_level(display->configuration.chip_select_gpio_number, 1);
        return operation_result == ESP_OK ? release_result : operation_result;
    }
}

/// @brief Acquire this transport's GPIO lines and optional bus resources.
esp_err_t kct_display_controllers_software_spi_initialize(
    kct_display_controllers *display)
{
    esp_err_t operation_result;
    operation_result = gpio_set_direction(
        display->configuration.chip_select_gpio_number,
        GPIO_MODE_OUTPUT);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    operation_result = gpio_set_direction(
        display->configuration.clock_gpio_number,
        GPIO_MODE_OUTPUT);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    operation_result = gpio_set_direction(
        display->configuration.data_gpio_number,
        GPIO_MODE_OUTPUT);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    operation_result = gpio_set_direction(
        display->configuration.data_command_gpio_number,
        GPIO_MODE_OUTPUT);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    if(display->configuration.reset_gpio_number >= 0) {
        operation_result = gpio_set_direction(
            display->configuration.reset_gpio_number,
            GPIO_MODE_OUTPUT);
        if(operation_result != ESP_OK) {
            return operation_result;
        }

        operation_result =
            gpio_set_level(display->configuration.reset_gpio_number, 1);
        if(operation_result != ESP_OK) {
            return operation_result;
        }
    }

    if(display->configuration.backlight_gpio_configured) {
        operation_result = gpio_set_direction(
            display->configuration.backlight_gpio_number,
            GPIO_MODE_OUTPUT);
        if(operation_result != ESP_OK) {
            return operation_result;
        }

        operation_result = gpio_set_level(
            display->configuration.backlight_gpio_number,
            display->configuration.backlight_active_level == 0u ? 1 : 0);
        if(operation_result != ESP_OK) {
            return operation_result;
        }
    }

    operation_result =
        gpio_set_level(display->configuration.chip_select_gpio_number, 1);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    operation_result = gpio_set_level(display->configuration.clock_gpio_number,
        0);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    operation_result = gpio_set_level(display->configuration.data_gpio_number,
        0);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    return gpio_set_level(display->configuration.data_command_gpio_number, 1);
}

/// @brief Release the transport and leave the backlight disabled.
esp_err_t kct_display_controllers_software_spi_deinitialize(
    kct_display_controllers *display)
{
    gpio_num_t gpio_numbers[6];
    esp_err_t first_error = ESP_OK;
    // Best-effort chip-select release; GPIO reset results determine cleanup
    /// completion.
    gpio_set_level(display->configuration.chip_select_gpio_number, 1);
    if(display->configuration.backlight_gpio_configured) {
        // Keep the panel dark while releasing its output pin.
        gpio_set_level(
            display->configuration.backlight_gpio_number,
            display->configuration.backlight_active_level == 0u ? 1 : 0);
    }

    gpio_numbers[0] = display->configuration.chip_select_gpio_number;
    gpio_numbers[1] = display->configuration.clock_gpio_number;
    gpio_numbers[2] = display->configuration.data_gpio_number;
    gpio_numbers[3] = display->configuration.data_command_gpio_number;
    gpio_numbers[4] = display->configuration.reset_gpio_number;
    gpio_numbers[5] = display->configuration.backlight_gpio_configured
        ? display->configuration.backlight_gpio_number
        : GPIO_NUM_NC;

    for(size_t gpio_index = 0u; gpio_index < 6u; gpio_index++) {
        if(gpio_numbers[gpio_index] < 0 || gpio_numbers[gpio_index] >=
            GPIO_NUM_MAX) {
            continue;
        }

        esp_err_t operation_result = gpio_reset_pin(gpio_numbers[gpio_index]);
        if(operation_result != ESP_OK && first_error == ESP_OK) {
            first_error = operation_result;
        }
    }

    return first_error;
}

// End of file.
