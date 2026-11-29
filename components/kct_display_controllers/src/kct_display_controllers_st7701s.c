///
/// @file kct_display_controllers_st7701s.c
///
/// @brief ST7701S chip-specific 9-bit SPI initialisation frames.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include "kct_display_controllers_st7701s.h"
#include "kct_display_controllers_chip.h"
#include "kct_io_expanders_tca9554.h"
#include "esp_rom_sys.h"

#if __has_include("soc/soc_caps.h")
#include "soc/soc_caps.h"
#endif
#if !__has_include("soc/soc_caps.h") || SOC_LCD_RGB_SUPPORTED

/// @brief Drive either an ESP GPIO or a borrowed TCA9554 output line.
/// @details The number is interpreted in the selected control domain.
static esp_err_t kct_display_controllers_st7701s_set_serial_level(
    const kct_display_controllers_configuration *configuration,
    gpio_num_t pin_number, bool high)
{
    if(configuration->serial_control_expander != NULL) {
        return kct_io_expanders_tca9554_set_level(
            configuration->serial_control_expander, (uint8_t)pin_number, high);
    }

    return gpio_set_level(pin_number, high ? 1u : 0u);
}

/// @brief Send a nine-bit command or data frame through the control GPIOs.
/// @details The leading bit identifies a command (zero) or data (one).
/// The configured clock edge and delay apply to every bit of the frame.
static esp_err_t kct_display_controllers_st7701s_send_nine_bits(
    const kct_display_controllers_configuration *configuration,
    bool data_mode, uint8_t value)
{
    const uint16_t transmission_frame =
        (data_mode ? 0x100u : 0u) | value;

    for(uint8_t bit_position = 0u; bit_position < 9u; bit_position++) {
        const uint32_t signal_level =
            (transmission_frame & (0x100u >> bit_position)) != 0u ? 1u : 0u;
        esp_err_t operation_result =
            kct_display_controllers_st7701s_set_serial_level(
                configuration, configuration->clock_gpio_number,
                configuration->st7701s_spi_falling_edge ? 1u : 0u);
        if(operation_result != ESP_OK) {
            return operation_result;
        }

        operation_result = kct_display_controllers_st7701s_set_serial_level(
            configuration, configuration->data_gpio_number, signal_level);
        if(operation_result != ESP_OK) {
            return operation_result;
        }

        if(configuration->clock_half_period_microseconds != 0u) {
            esp_rom_delay_us(
                configuration->clock_half_period_microseconds);
        }

        operation_result = kct_display_controllers_st7701s_set_serial_level(
            configuration, configuration->clock_gpio_number,
            configuration->st7701s_spi_falling_edge ? 0u : 1u);
        if(operation_result != ESP_OK) {
            return operation_result;
        }

        if(configuration->clock_half_period_microseconds != 0u) {
            esp_rom_delay_us(
                configuration->clock_half_period_microseconds);
        }
    }
    return ESP_OK;
}

/// @brief Send a nine-bit command followed by any nine-bit data frames.
/// @note Framing completes before the RGB scanout driver is started.
esp_err_t kct_display_controllers_st7701s_write_command(
    kct_display_controllers *display, uint8_t command,
    const uint8_t *data_bytes, size_t data_size)
{
    if(display == NULL || (data_size > 0u && data_bytes == NULL)) {
        return ESP_ERR_INVALID_ARG;
    }

    if(display->rgb_panel != NULL) {
        return ESP_ERR_NOT_SUPPORTED;
    }

    const kct_display_controllers_configuration *configuration =
        &display->configuration;
    esp_err_t operation_result =
        kct_display_controllers_st7701s_set_serial_level(
            configuration, configuration->chip_select_gpio_number, false);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    operation_result = kct_display_controllers_st7701s_send_nine_bits(
        configuration, false, command);
    for(size_t data_index = 0u;
        data_index < data_size && operation_result == ESP_OK;
        data_index++) {
        operation_result = kct_display_controllers_st7701s_send_nine_bits(
            configuration, true, data_bytes[data_index]);
    }

    // Always release chip select after sending begins, even on GPIO failure.
    const esp_err_t release_result =
        kct_display_controllers_st7701s_set_serial_level(
            configuration, configuration->chip_select_gpio_number, true);

    return operation_result == ESP_OK ? release_result : operation_result;
}

#else

/// @brief Reject serial control when this target has no RGB peripheral.
esp_err_t kct_display_controllers_st7701s_write_command(
    kct_display_controllers *display __attribute__((unused)),
    uint8_t command __attribute__((unused)),
    const uint8_t *data_bytes __attribute__((unused)),
    size_t data_size __attribute__((unused)))
{
    return ESP_ERR_NOT_SUPPORTED;
}

#endif

/// @brief Run the panel-provided ST7701S startup command table.
esp_err_t kct_display_controllers_st7701s_initialize(
    kct_display_controllers *display)
{
    return kct_display_controllers_chip_run_initialization_table(display);
}

/// @brief Require RGB scanout, a startup table and zero rotation.
esp_err_t kct_display_controllers_st7701s_validate_configuration(
    const kct_display_controllers_configuration *configuration)
{
    if(configuration == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if(configuration->bus != KCT_DISPLAY_CONTROLLERS_BUS_RGB ||
        configuration->initialization_command_count == 0u ||
        configuration->rotation != KCT_DISPLAY_CONTROLLERS_ROTATION_ZERO) {
        return ESP_ERR_NOT_SUPPORTED;
    }

    return ESP_OK;
}

// End of file.
