///
/// @file kct_display_controllers_st7262.c
///
/// @brief ST7262 16-bit register-write transport for RGB LCD configuration.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include "esp_rom_sys.h"
#include "kct_display_controllers_st7262.h"
#include "kct_display_controllers_chip.h"

/// @brief Send a 16-clock frame containing a register address and value.
/// @note ST7262 uses seven address bits and one data byte, not the
/// ST7701S nine-bit command/data framing. CS stays low for 16 clocks.
/// @param display Prepared RGB display, before starting scanout.
/// @param register_address Seven-bit ST7262 register address.
/// @param data_bytes Pointer to the one-byte register value.
/// @param data_size Must be exactly one byte.
/// @return ESP_OK or the first argument or GPIO error.
esp_err_t kct_display_controllers_st7262_write_command(
    kct_display_controllers *display, uint8_t register_address,
    const uint8_t *data_bytes, size_t data_size)
{
    if(display == NULL || data_bytes == NULL || data_size != 1u ||
        register_address > 0x7Fu) {
        return ESP_ERR_INVALID_ARG;
    }

    if(display->rgb_panel != NULL) {
        return ESP_ERR_NOT_SUPPORTED;
    }

    const kct_display_controllers_configuration *configuration =
        &display->configuration;
    const uint16_t register_frame =
        (register_address << 8u) | data_bytes[0];
    esp_err_t operation_result = gpio_set_level(
        configuration->chip_select_gpio_number, 0u);

    // The first clock carries the register read/write bit (always zero).
    for(uint8_t bit_position = 0u;
        bit_position < 16u && operation_result == ESP_OK;
        bit_position++) {
        const uint32_t signal_level =
            (register_frame & (0x8000u >> bit_position)) != 0u ? 1u : 0u;
        operation_result = gpio_set_level(
            configuration->clock_gpio_number,
            configuration->st7701s_spi_falling_edge ? 1u : 0u);
        if(operation_result == ESP_OK) {
            operation_result = gpio_set_level(
                configuration->data_gpio_number, signal_level);
        }

        if(operation_result == ESP_OK &&
            configuration->clock_half_period_microseconds != 0u) {
            esp_rom_delay_us(
                configuration->clock_half_period_microseconds);
        }

        if(operation_result == ESP_OK) {
            operation_result = gpio_set_level(
                configuration->clock_gpio_number,
                configuration->st7701s_spi_falling_edge ? 0u : 1u);
        }

        if(operation_result == ESP_OK &&
            configuration->clock_half_period_microseconds != 0u) {
            esp_rom_delay_us(
                configuration->clock_half_period_microseconds);
        }
    }

    // Always deassert chip select after a started transfer.
    const esp_err_t release_result = gpio_set_level(
        configuration->chip_select_gpio_number, 1u);
    return operation_result == ESP_OK ? release_result : operation_result;
}

/// @brief Run the ST7262 panel-provided register startup commands.
esp_err_t kct_display_controllers_st7262_initialize(
    kct_display_controllers *display)
{
    return kct_display_controllers_chip_run_initialization_table(display);
}

/// @brief Require RGB scanout and a panel-supplied register sequence.
esp_err_t kct_display_controllers_st7262_validate_configuration(
    const kct_display_controllers_configuration *configuration)
{
    if(configuration == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if(configuration->bus != KCT_DISPLAY_CONTROLLERS_BUS_RGB ||
        configuration->color_inversion_enabled ||
        configuration->initialization_command_count == 0u ||
        configuration->rotation != KCT_DISPLAY_CONTROLLERS_ROTATION_ZERO) {
        return ESP_ERR_NOT_SUPPORTED;
    }

    return ESP_OK;
}

// End of file.
