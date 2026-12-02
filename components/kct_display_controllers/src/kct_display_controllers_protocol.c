///
/// @file kct_display_controllers_protocol.c
///
/// @brief Dispatches display transports and manages bus GPIO resources.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "esp_rom_sys.h"

#include "kct_display_controllers_protocol.h"
#include "kct_display_controllers_qspi.h"
#include "kct_display_controllers_spi.h"
#include "kct_display_controllers_software_spi.h"
#include "kct_display_controllers_rgb.h"
#include "kct_display_controllers_st7701s.h"
#include "kct_display_controllers_st7262.h"

/// @brief Delay for a millisecond duration without overflowing the ROM delay
/// API.
/// @param delay_milliseconds Requested delay in milliseconds.
void kct_display_controllers_protocol_delay(uint32_t delay_milliseconds)
{
    // Whole scheduler ticks should not keep the CPU busy while the LCD
    // settles. Only the final short interval needs the ROM microsecond delay.
    const uint32_t tick_milliseconds = portTICK_PERIOD_MS;
    if(tick_milliseconds > 0u && delay_milliseconds >= tick_milliseconds) {
        const uint32_t ticks = delay_milliseconds / tick_milliseconds;
        vTaskDelay(ticks);
        delay_milliseconds -= ticks * tick_milliseconds;
    }

    if(delay_milliseconds != 0u) {
        esp_rom_delay_us(delay_milliseconds * 1000u);
    }
}

/// @brief Send a controller command and its optional data payload in one CS
/// transaction.
/// @param display Initialised display instance.
/// @param command Controller command byte.
/// @param data_bytes Borrowed payload buffer, or NULL when data_size is zero.
/// @param data_size Number of payload bytes.
/// @return The first GPIO or transmit error, otherwise the CS release result.
/// @brief Send a command using the selected serial control protocol.
esp_err_t kct_display_controllers_protocol_write_command(
    kct_display_controllers *display,
    uint8_t command,
    const uint8_t *data_bytes,
    size_t data_size)
{
    if(display == NULL || !display->initialized || (data_size > 0u &&
        data_bytes == NULL)) {
        return ESP_ERR_INVALID_ARG;
    }

    if(display->configuration.bus == KCT_DISPLAY_CONTROLLERS_BUS_QSPI) {
        return kct_display_controllers_qspi_write_command(display, command,
            data_bytes, data_size);
    }

    if(display->configuration.bus ==
        KCT_DISPLAY_CONTROLLERS_BUS_HARDWARE_SPI) {
        return kct_display_controllers_spi_write_command(display, command,
            data_bytes, data_size);
    }

    if(display->configuration.bus == KCT_DISPLAY_CONTROLLERS_BUS_RGB) {
        // ST7262 writes 16-bit register/value pairs, not ST7701S D/C frames.
        if(display->configuration.controller ==
            KCT_DISPLAY_CONTROLLERS_CONTROLLER_ST7262) {
            return kct_display_controllers_st7262_write_command(display,
                command,
                data_bytes, data_size);
        }

        return kct_display_controllers_st7701s_write_command(display, command,
            data_bytes, data_size);
    }

    return kct_display_controllers_software_spi_write_command(display,
        command, data_bytes, data_size);
}


/// @brief Validate all configured GPIO numbers against the active ESP-IDF
/// target.
/// @param configuration Display configuration to inspect.
/// @return true when every required and optional pin is valid.
bool kct_display_controllers_protocol_validate_pins(
    const kct_display_controllers_configuration *configuration)
{
    gpio_num_t gpio_numbers[8];
    size_t pin_count = 0u;
    if(configuration->bus == KCT_DISPLAY_CONTROLLERS_BUS_RGB) {
        return kct_display_controllers_rgb_validate_configuration(
            configuration);
    }

    if(configuration->bus != KCT_DISPLAY_CONTROLLERS_BUS_QSPI &&
        configuration->bus != KCT_DISPLAY_CONTROLLERS_BUS_SOFTWARE_SPI &&
        configuration->bus != KCT_DISPLAY_CONTROLLERS_BUS_HARDWARE_SPI) {
            return false;
    }

    const bool uses_quad_spi =
        configuration->bus == KCT_DISPLAY_CONTROLLERS_BUS_QSPI;
    const bool uses_hardware_spi = configuration->bus ==
        KCT_DISPLAY_CONTROLLERS_BUS_HARDWARE_SPI;
    if(uses_hardware_spi &&
        (configuration->controller !=
            KCT_DISPLAY_CONTROLLERS_CONTROLLER_ST7796S ||
         configuration->qspi_clock_frequency_hertz < 1000000u ||
         configuration->qspi_clock_frequency_hertz > 40000000u ||
         configuration->qspi_host > 2u)) {
        return false;
    }

    if(uses_quad_spi && ((configuration->controller !=
        KCT_DISPLAY_CONTROLLERS_CONTROLLER_NV3041A &&
        configuration->controller != KCT_DISPLAY_CONTROLLERS_CONTROLLER_CO5300)
            ||
        configuration->qspi_clock_frequency_hertz < 1000000u ||
        configuration->qspi_clock_frequency_hertz > 40000000u ||
        configuration->qspi_host > 2u ||
        configuration->data_command_gpio_number != GPIO_NUM_NC)) {
            return false;
    }

    gpio_numbers[pin_count++] = configuration->chip_select_gpio_number;
    gpio_numbers[pin_count++] = configuration->clock_gpio_number;
    gpio_numbers[pin_count++] = configuration->data_gpio_number;

    if(uses_quad_spi) {
        gpio_numbers[pin_count++] = configuration->qspi_data1_gpio_number;
        gpio_numbers[pin_count++] = configuration->qspi_data2_gpio_number;
        gpio_numbers[pin_count++] = configuration->qspi_data3_gpio_number;
    } else {
        gpio_numbers[pin_count++] = configuration->data_command_gpio_number;
    }

    if(configuration->reset_gpio_number != GPIO_NUM_NC) {
        gpio_numbers[pin_count++] = configuration->reset_gpio_number;
    }

    if(configuration->backlight_gpio_configured) {
        if(configuration->backlight_active_level > 1u) return false;
        gpio_numbers[pin_count++] = configuration->backlight_gpio_number;
    }

    for(size_t pin_index = 0u; pin_index < pin_count; pin_index++) {
        if(gpio_numbers[pin_index] < 0 ||
            gpio_numbers[pin_index] >= GPIO_NUM_MAX) {
            return false;
        }

        for(size_t other_pin_index =
            pin_index + 1u; other_pin_index < pin_count; other_pin_index++) {
            if(gpio_numbers[pin_index] ==
                gpio_numbers[other_pin_index]) return false;
        }
    }

    return true;
}

/// @brief Prepare the selected transport in its inactive state.
/// @param display Display instance with a copied configuration.
/// @return The first GPIO configuration or output-level error.
esp_err_t kct_display_controllers_protocol_initialize(kct_display_controllers
        *display)
{
    switch(display->configuration.bus) {
        case KCT_DISPLAY_CONTROLLERS_BUS_RGB:
            return kct_display_controllers_rgb_initialize(display);
        case KCT_DISPLAY_CONTROLLERS_BUS_QSPI:
            return kct_display_controllers_qspi_initialize(display);
        case KCT_DISPLAY_CONTROLLERS_BUS_HARDWARE_SPI:
            return kct_display_controllers_spi_initialize(display);
        case KCT_DISPLAY_CONTROLLERS_BUS_SOFTWARE_SPI:
            return kct_display_controllers_software_spi_initialize(display);
        default:
            return ESP_ERR_NOT_SUPPORTED;
    }
}

/// @brief Release every GPIO and bus resource owned by a display.
/// @param display Display instance whose GPIOs are to be reset.
/// @return The first GPIO reset error, or ESP_OK.
esp_err_t kct_display_controllers_protocol_deinitialize(
        kct_display_controllers *display)
{
    switch(display->configuration.bus) {
        case KCT_DISPLAY_CONTROLLERS_BUS_RGB:
            return kct_display_controllers_rgb_deinitialize(display);
        case KCT_DISPLAY_CONTROLLERS_BUS_QSPI:
            return kct_display_controllers_qspi_deinitialize(display);
        case KCT_DISPLAY_CONTROLLERS_BUS_HARDWARE_SPI:
            return kct_display_controllers_spi_deinitialize(display);
        case KCT_DISPLAY_CONTROLLERS_BUS_SOFTWARE_SPI:
            return kct_display_controllers_software_spi_deinitialize(display);
        default:
            return ESP_ERR_NOT_SUPPORTED;
    }
}

/// @brief Write data through the selected transport, keeping QSPI command
/// state separate from hardware SPI and software SPI raw data transfers.
esp_err_t kct_display_controllers_protocol_write_data(
    kct_display_controllers *display, const uint8_t *data, size_t data_size)
{
    if(display->configuration.bus == KCT_DISPLAY_CONTROLLERS_BUS_RGB) {
        return ESP_ERR_NOT_SUPPORTED;
    }

    if(display->configuration.bus == KCT_DISPLAY_CONTROLLERS_BUS_QSPI) {
        if(!display->qspi_command_issued) {
            return ESP_ERR_INVALID_STATE;
        }
        return display->qspi_last_command == 0x2Cu
            ? kct_display_controllers_qspi_write_data(display, data, data_size)
            : kct_display_controllers_qspi_write_command(display,
                display->qspi_last_command, data, data_size);
    }

    if(display->configuration.bus ==
        KCT_DISPLAY_CONTROLLERS_BUS_HARDWARE_SPI) {
        return kct_display_controllers_spi_write_data(display, data, data_size);
    }

    return kct_display_controllers_software_spi_write_data(display,
        data, data_size);
}

/// @brief Stream a repeated pixel value through the selected serial bus.
esp_err_t kct_display_controllers_protocol_fill(
    kct_display_controllers *display, uint16_t pixel_colour, uint32_t count)
{
    if(display->configuration.bus == KCT_DISPLAY_CONTROLLERS_BUS_QSPI) {
        return kct_display_controllers_qspi_fill_pixels(display, pixel_colour,
            count);
    }

    if(display->configuration.bus ==
        KCT_DISPLAY_CONTROLLERS_BUS_HARDWARE_SPI) {
        return kct_display_controllers_spi_fill_pixels(display, pixel_colour,
            count);
    }

    if(display->configuration.bus == KCT_DISPLAY_CONTROLLERS_BUS_SOFTWARE_SPI) {
        return kct_display_controllers_software_spi_fill(display,
            pixel_colour, count);
    }

    return ESP_ERR_NOT_SUPPORTED;
}

// End of file.
