///
/// @file kct_device_configuration_mcu_controller_boards.h
///
/// @brief MCU controller-board profile types and generated build configuration.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "driver/gpio.h"

/// @brief Fixed numbers of logical header pins in the supported board schema.
/// @details Unverified header pins are preserved as -1 rather than inferred.
enum {
    KCT_MCU_CONTROLLER_BOARDS_DIGITAL_PIN_COUNT = 14,
    KCT_MCU_CONTROLLER_BOARDS_ANALOG_PIN_COUNT = 6
};

/// @brief Identifies one of the supported controller-board profiles.
typedef enum {
    /// @brief Represents controller board model espduino s3.
    KCT_MCU_CONTROLLER_BOARDS_MODEL_ESPDUINO_S3 = 0,
    /// @brief Represents controller board model keyestudio esp32 s3 pro.
    KCT_MCU_CONTROLLER_BOARDS_MODEL_KEYESTUDIO_ESP32_S3_PRO,
    KCT_MCU_CONTROLLER_BOARDS_MODEL_GENERIC,
    /// @brief Integrated GUITION JC4827W543C controller board.
    KCT_MCU_CONTROLLER_BOARDS_MODEL_GUITION_JC4827W543C,
    /// @brief Integrated Waveshare 4B controller board.
    KCT_MCU_CONTROLLER_BOARDS_MODEL_WAVESHARE_ESP32_S3_TOUCH_LCD_4B
} kct_mcu_controller_boards_model;

/// @brief Identifies a documented onboard signal on the selected controller
/// board.
typedef enum {
    /// @brief Addressable RGB LED data.
    KCT_MCU_CONTROLLER_BOARDS_FIXED_GPIO_RGB_LED_DATA = 0,
    /// @brief Current-sense amplifier output.
    KCT_MCU_CONTROLLER_BOARDS_FIXED_GPIO_CURRENT_SENSE_OUTPUT,
    /// @brief MicroSD DAT3 / SPI chip-select.
    KCT_MCU_CONTROLLER_BOARDS_FIXED_GPIO_SD_CARD_CHIP_SELECT,
    /// @brief MicroSD CMD / SPI MOSI.
    KCT_MCU_CONTROLLER_BOARDS_FIXED_GPIO_SD_CARD_COMMAND,
    /// @brief MicroSD clock / SPI SCK.
    KCT_MCU_CONTROLLER_BOARDS_FIXED_GPIO_SD_CARD_CLOCK,
    /// @brief MicroSD DAT0 / SPI MISO.
    KCT_MCU_CONTROLLER_BOARDS_FIXED_GPIO_SD_CARD_DATA_ZERO,
    KCT_MCU_CONTROLLER_BOARDS_FIXED_GPIO_USB_DATA_PLUS, ///< USB OTG D+.
    KCT_MCU_CONTROLLER_BOARDS_FIXED_GPIO_USB_DATA_MINUS, ///< USB OTG D-.
    KCT_MCU_CONTROLLER_BOARDS_FIXED_GPIO_COUNT
} kct_mcu_controller_boards_fixed_gpio;

/// @brief Stores the logical Arduino-style and peripheral GPIO assignments for
/// a board.
typedef struct {
    /// @brief GPIO assignments for logical digital pins D0 through D13.
    gpio_num_t
        digital_gpio_numbers[KCT_MCU_CONTROLLER_BOARDS_DIGITAL_PIN_COUNT];
    /// @brief GPIO assignments for logical analogue pins A0 through A5.
    gpio_num_t analog_gpio_numbers[KCT_MCU_CONTROLLER_BOARDS_ANALOG_PIN_COUNT];
    gpio_num_t i2c_data_gpio_number; ///< Optional I2C SDA pin assignment.
    gpio_num_t i2c_clock_gpio_number; ///< Optional I2C SCL pin assignment.
    /// @brief Optional SPI chip-select pin assignment.
    gpio_num_t spi_chip_select_gpio_number;
    gpio_num_t spi_clock_gpio_number; ///< Optional SPI clock pin assignment.
    /// @brief Optional SPI controller-output / MOSI pin assignment.
    gpio_num_t spi_controller_out_gpio_number;
    /// @brief Optional SPI controller-input / MISO pin assignment.
    gpio_num_t spi_controller_in_gpio_number;
    /// @brief Optional UART transmit pin assignment.
    gpio_num_t uart_transmit_gpio_number;
    /// @brief Optional UART receive pin assignment.
    gpio_num_t uart_receive_gpio_number;
    /// @brief Optional onboard LED GPIO when documented for the selected board.
    gpio_num_t onboard_led_gpio_number;
} kct_mcu_controller_boards_pin_mapping;

/// @brief The board's declared ESP-NOW capability, not driver readiness.
/// @details Auto leaves capability discovery to the running chip.
typedef enum {
    KCT_MCU_CONTROLLER_BOARDS_ESP_NOW_AUTO = 0,
    KCT_MCU_CONTROLLER_BOARDS_ESP_NOW_SUPPORTED,
    KCT_MCU_CONTROLLER_BOARDS_ESP_NOW_NOT_SUPPORTED
} kct_mcu_controller_boards_esp_now_support;

/// @brief Wireless support declared by the chosen board profile.
/// @details Auto means that the actual chip must be checked at runtime.
typedef enum {
    KCT_MCU_CONTROLLER_BOARDS_WIRELESS_AUTO = 0,
    KCT_MCU_CONTROLLER_BOARDS_WIRELESS_SUPPORTED,
    KCT_MCU_CONTROLLER_BOARDS_WIRELESS_NOT_SUPPORTED
} kct_mcu_controller_boards_wireless_support;

/// @brief SPI host chosen explicitly for an SD card on this board.
/// @details SPI2 and SPI3 use ESP-IDF's stable host indices, 1 and 2.
/// None means that this board does not declare an SD-card SPI bus.
/// The actual chip's SPI_HOST_MAX is checked before any bus is allocated.
typedef enum {
    KCT_MCU_CONTROLLER_BOARDS_SD_CARD_SPI_HOST_NONE = 0,
    KCT_MCU_CONTROLLER_BOARDS_SD_CARD_SPI_HOST_SPI2 = 1,
    KCT_MCU_CONTROLLER_BOARDS_SD_CARD_SPI_HOST_SPI3 = 2
} kct_mcu_controller_boards_sd_card_spi_host;

/// @brief Generated MCU-board identity, pinout and dedicated connections.
/// @details The selected YAML values are compiled into an immutable object.
/// Unknown or undocumented GPIO assignments use -1.
typedef struct {
    /// @brief Unique identifier used for selecting this board profile.
    const char *device_id;
    const char *device_name; ///< Human-readable board description.
    const char *manufacturer; ///< Manufacturer string, empty if not recorded.
    const char *device_model; ///< Product model name from YAML.
    const char *hardware_revision; ///< Revision string, empty if not known.
    const char *microcontroller_chip; ///< Configured chip requirement, or any.
    const char *microcontroller_module; ///< Module variant, if documented.
    /// @brief Minimum expected physical flash, or zero if unspecified.
    uint32_t minimum_flash_bytes;
    /// @brief Minimum initialised heap-visible PSRAM, or zero if unspecified.
    uint32_t minimum_accessible_psram_bytes;
    /// @brief Board capability from wireless.esp_now in the YAML profile.
    kct_mcu_controller_boards_esp_now_support esp_now_support;
    /// @brief Board's declared support for local Wi-Fi.
    kct_mcu_controller_boards_wireless_support wifi_support;
    /// @brief Board's declared support for Bluetooth Classic.
    kct_mcu_controller_boards_wireless_support bluetooth_classic_support;
    /// @brief Board's declared support for Bluetooth Low Energy (BLE).
    kct_mcu_controller_boards_wireless_support bluetooth_ble_support;
    /// @brief SD-card SPI controller from storage.sd_card_spi_host.
    kct_mcu_controller_boards_sd_card_spi_host sd_card_spi_host;
    /// @brief Known board enum or generic template.
    kct_mcu_controller_boards_model board_model;
    /// @brief Logical pins and commonly used peripheral connections.
    kct_mcu_controller_boards_pin_mapping pin_mapping;
    /// @brief Dedicated onboard signals, with -1 for unknown pins.
    gpio_num_t fixed_gpio_numbers[KCT_MCU_CONTROLLER_BOARDS_FIXED_GPIO_COUNT];
} kct_device_configuration_mcu_controller_boards_build_configuration;

/// @brief Immutable MCU-board profile object emitted by the host-side
/// generator.
/// @note The GPIO fields are declarations, not runtime reservations.
extern const kct_device_configuration_mcu_controller_boards_build_configuration
    kct_device_configuration_mcu_controller_boards_build_config;

/// @brief Access the generated MCU-controller-board configuration.
/// @details The C object represents the board chosen at configure time, not a
/// board identified at run time.
/// @return An immutable MCU-board profile selected for this build.
const kct_device_configuration_mcu_controller_boards_build_configuration *
kct_device_configuration_get_mcu_controller_boards_build_profile(void);

/// @brief Compare a configured chip requirement with a detected chip name.
/// @details A configured value of any accepts a non-empty detected chip;
/// otherwise chip names must match exactly. Missing names are rejected.
/// @param configured_chip Requested chip model, or the literal string any.
/// @param detected_chip Detected chip model name.
/// @return true if the detected chip satisfies the configured requirement.
bool kct_device_configuration_chip_is_compatible(
    const char *configured_chip, const char *detected_chip);


// End of file.
