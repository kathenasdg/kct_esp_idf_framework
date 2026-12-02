///
/// @file kct_device_configuration_display_controllers.h
///
/// @brief Shared build-time device profile metadata selected from
/// per-device YAML.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "driver/gpio.h"

/// @brief Identifies a known or generic device profile.
/// @details These enum values identify compiled profile families; their
/// presence does not imply that the connected hardware has been autodetected.
typedef enum {
    // Unwired or deliberately non-specific display template.
    KCT_DEVICE_CONFIGURATION_MODEL_GENERIC = 0,
     // Integrated GUITION display and controller-board profile.
    KCT_DEVICE_CONFIGURATION_MODEL_GUITION_JC4827W543C,
    /// @brief Waveshare integrated 480 by 480 RGB display board.
    KCT_DEVICE_CONFIGURATION_MODEL_WAVESHARE_ESP32_S3_TOUCH_LCD_4B
} kct_device_configuration_device_model;

/// @brief Identifies the touch-controller selection stored in a device profile.
/// @details A concrete controller chooses a driver, whereas AUTOMATIC permits
/// probing of supported controllers and NONE disables touch selection.
typedef enum {
    /// @brief Probe the supported automatically detectable controllers.
    KCT_DEVICE_CONFIGURATION_TOUCH_SELECTION_AUTOMATIC = 0,
    /// @brief Use the GT911 touch controller.
    KCT_DEVICE_CONFIGURATION_TOUCH_SELECTION_GT911,
    /// @brief Use the generic touch-controller selection.
    KCT_DEVICE_CONFIGURATION_TOUCH_SELECTION_GENERIC,
    /// @brief No touch controller is selected.
    KCT_DEVICE_CONFIGURATION_TOUCH_SELECTION_NONE,
    /// @brief Indicate an unsupported or unrecognised selection.
    KCT_DEVICE_CONFIGURATION_TOUCH_SELECTION_UNSUPPORTED,
    /// @brief Use the FT6336U touch controller.
    KCT_DEVICE_CONFIGURATION_TOUCH_SELECTION_FT6336U,
    /// @brief Use the CST816S touch controller.
    KCT_DEVICE_CONFIGURATION_TOUCH_SELECTION_CST816S,
    /// @brief Use the CST9220 touch controller.
    KCT_DEVICE_CONFIGURATION_TOUCH_SELECTION_CST9220
} kct_device_configuration_touch_selection;

/// @brief Optional I2S audio wiring belonging to a display-controller board.
/// @details An unwired device has both directions disabled. A single I2S port
/// supplies the same bit and word clocks to both directions when both are
/// enabled. GPIO_NUM_NC (-1) means a connection does not exist.
typedef struct {
    const char *interface_name; ///< "I2S" or "none" from the device YAML.
    const char *codec_name; ///< Optional codec identity, or "none".
    uint32_t sample_rate_hertz; ///< PCM sample rate, identical for TX and RX.
    gpio_num_t bit_clock_gpio_number; ///< Serial bit clock (BCLK).
    gpio_num_t word_select_gpio_number; ///< Left/right word clock (WS/LRCK).
    gpio_num_t data_out_gpio_number; ///< MCU output to DAC/amplifier.
    gpio_num_t data_in_gpio_number; ///< MCU input from I2S microphone/ADC.
    gpio_num_t master_clock_gpio_number; ///< Optional MCLK, or -1.
    gpio_num_t amplifier_enable_gpio_number; ///< Optional amplifier enable.
    uint8_t i2s_port; ///< ESP-IDF I2S controller 0 or 1.
    uint8_t bits_per_sample; ///< 16 or 32-bit signed PCM samples.
    uint8_t channels; ///< One channel (mono) or two (stereo).
    uint8_t amplifier_enable_active_level; ///< Amplifier active level, 0/1.
    bool output_enabled; ///< A physical I2S sound output is connected.
    bool input_enabled; ///< A physical I2S sound input is connected.
} kct_device_configuration_audio_configuration;

/// @brief Describes the selected device YAML profile compiled into the
/// firmware.
/// @details GPIO fields use gpio_num_t, with GPIO_NUM_NC indicating an
/// unassigned connection. String values are borrowed from generated read-only
/// storage and must not be freed.
/// @note A complete GPIO map is not by itself evidence of working hardware.
typedef struct {
    /// @brief Known board enumeration or generic template.
    kct_device_configuration_device_model device_model;
    const char *device_id; ///< Unique identifier used by the YAML generator.
    const char *device_name; ///< Human-readable product description.
    const char *manufacturer; ///< Manufacturer or empty string if unknown.
    const char *model_name; ///< Product model as listed in YAML.
    const char *hardware_revision; ///< Hardware revision, possibly empty.
    /// @brief Required chip name, or any for generic profiles.
    const char *microcontroller_chip;
    const char *microcontroller_module; ///< Module type, if documented.
    /// @brief Display IC driver name, such as NV3041A.
    const char *display_controller_name;
    const char *display_interface; ///< Declared panel bus, such as SPI or QSPI.
    uint16_t panel_width_pixels; ///< Physical panel width, in pixels.
    uint16_t panel_height_pixels; ///< Physical panel height, in pixels.
    /// @brief Initial panel rotation in degrees: 0, 90, 180 or 270.
    uint16_t default_rotation;
    /// @brief Display bus chip-select pin, or -1 if unassigned.
    gpio_num_t display_chip_select_gpio_number;
    /// @brief Display serial clock GPIO, or -1 if unassigned.
    gpio_num_t display_clock_gpio_number;
    gpio_num_t display_data_out_gpio_number; ///< SPI MOSI or QSPI data line 0.
    gpio_num_t display_data_in_gpio_number; ///< SPI MISO or QSPI data line 1.
    /// @brief SPI command/data select; -1 for QSPI inline commands.
    gpio_num_t display_data_command_gpio_number;
    /// @brief QSPI data line 2, or -1 when unused.
    gpio_num_t display_qspi_data2_gpio_number;
    /// @brief QSPI data line 3, or -1 when unused.
    gpio_num_t display_qspi_data3_gpio_number;
    /// @brief Requested QSPI clock frequency in hertz.
    uint32_t display_qspi_clock_frequency_hertz;
    /// @brief Optional display reset connection; -1 when absent.
    gpio_num_t display_reset_gpio_number;
    /// @brief Optional backlight control GPIO; -1 when absent.
    gpio_num_t display_backlight_gpio_number;
    const char *touch_controller_name; ///< Touch controller IC name from YAML.
    /// @brief Touch sensing method, for example capacitive.
    const char *touch_technology;
    /// @brief Touch bus type, currently I2C for runtime support.
    const char *touch_interface;
    /// @brief Touch driver selection, including automatic and none.
    kct_device_configuration_touch_selection touch_selection;
    /// @brief Touch I2C SDA GPIO, or -1 if missing.
    gpio_num_t touch_i2c_data_gpio_number;
    /// @brief Touch I2C SCL GPIO, or -1 if missing.
    gpio_num_t touch_i2c_clock_gpio_number;
    /// @brief Optional touch reset GPIO; -1 when not wired.
    gpio_num_t touch_reset_gpio_number;
    /// @brief Optional touch interrupt GPIO; -1 when not wired.
    gpio_num_t touch_interrupt_gpio_number;
    /// @brief Requested touch I2C clock in hertz.
    uint32_t touch_i2c_clock_frequency_hertz;
    const char *notes; ///< Additional human-readable profile information.
    /// @brief I2S sound connections supplied by the display-board profile.
    kct_device_configuration_audio_configuration audio;

    // Keep the one-byte settings together to minimise structure alignment
    // padding.
    int8_t touch_i2c_address; ///< Seven-bit I2C address; -1 when unconfigured.
    /// @brief Logical QSPI host: 1=SPI2, 2=SPI3 (not a GPIO number).
    uint8_t display_qspi_host;
    /// @brief I2C controller index, 0 or 1 (not the touch device address).
    uint8_t touch_i2c_port;
    /// @brief Logic level (0 or 1) that turns the backlight on.
    uint8_t display_backlight_active_level;
    /// @brief Initial colour-inversion state requested by the device profile.
    bool display_color_inversion_enabled;
    /// @brief Whether the YAML declares a usable display GPIO map.
    bool display_gpio_mapping_complete;
    /// @brief Whether the configured display driver is supported.
    bool display_driver_supported;
    /// @brief Whether runtime touch setup is enabled for this profile.
    bool touch_runtime_supported;
    /// @brief Whether display and main MCU are on one integrated device.
    bool integrated_main_controller;
} kct_device_configuration_profile;

/// @brief Access the generated display-controller-board configuration.
/// @details The build selects exactly one display YAML profile; the generated C
/// object is immutable and lives for the duration of the firmware.
/// @return The selected display profile; no physical autodetection is
/// performed.
const kct_device_configuration_profile *
kct_device_configuration_get_display_controller_boards_build_profile(void);

// End of file.
