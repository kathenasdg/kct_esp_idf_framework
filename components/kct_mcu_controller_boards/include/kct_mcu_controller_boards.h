///
/// @file kct_mcu_controller_boards.h
///
/// @brief Public controller-board data, build-time device selection, and GPIO
/// lookup APIs.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#include "driver/gpio.h"
#include "esp_err.h"

#include "kct_esp_microcontrollers.h"
#include "kct_device_configuration_mcu_controller_boards.h"
#include "kct_device_configuration.h"

/// @brief Report the board declaration alongside current ESP-NOW readiness.
/// @details The board selection cannot start Wi-Fi or ESP-NOW.
typedef struct {
    /// @brief Declared support in the selected board YAML file.
    kct_mcu_controller_boards_esp_now_support configured_support;
    /// @brief Live state from the microcontroller and ESP-IDF drivers.
    kct_esp_microcontrollers_esp_now_snapshot runtime;
} kct_mcu_controller_boards_esp_now_snapshot;

/// @brief Check ESP-NOW for the selected build-time board profile.
/// @details No board initialisation or wireless changes are required.
/// @param report Caller-owned report, cleared on each check.
/// @return ESP_OK for known states; otherwise an ESP-IDF error.
esp_err_t kct_mcu_controller_boards_inspect_esp_now(
    kct_mcu_controller_boards_esp_now_snapshot *report);

/// @brief Return the board declaration in plain English.
const char *kct_mcu_controller_boards_describe_esp_now_support(
    kct_mcu_controller_boards_esp_now_support support);

/// @brief Pair one board wireless declaration with a live chip check.
typedef struct {
    kct_mcu_controller_boards_wireless_support configured_support;
    kct_esp_microcontrollers_wireless_information runtime;
} kct_mcu_controller_boards_wireless_report;

/// @brief Inspect Wi-Fi using the selected board's expected capability.
esp_err_t kct_mcu_controller_boards_check_wifi(
    kct_mcu_controller_boards_wireless_report *report);

/// @brief Inspect Bluetooth Classic using the selected board profile.
esp_err_t kct_mcu_controller_boards_check_bluetooth_classic(
    kct_mcu_controller_boards_wireless_report *report);

/// @brief Inspect Bluetooth Low Energy using the selected board profile.
esp_err_t kct_mcu_controller_boards_check_bluetooth_ble(
    kct_mcu_controller_boards_wireless_report *report);

/// @brief Return a board's wireless declaration in plain English.
const char *kct_mcu_controller_boards_get_wireless_support_name(
    kct_mcu_controller_boards_wireless_support support);

/// @brief State whether measured hardware satisfies the selected YAML board
/// profile.
typedef enum {
    /// @brief All testable requirements satisfied; board identity not proven.
    KCT_MCU_CONTROLLER_BOARDS_HARDWARE_COMPATIBLE = 0,
    /// @brief Confirmed mismatch in chip, memory or wired pins.
    KCT_MCU_CONTROLLER_BOARDS_HARDWARE_INCOMPATIBLE,
    /// @brief A required profile or hardware measurement is missing.
    KCT_MCU_CONTROLLER_BOARDS_HARDWARE_INCOMPLETE,
    /// @brief Hardware discovery has not succeeded.
    KCT_MCU_CONTROLLER_BOARDS_HARDWARE_UNAVAILABLE
} kct_mcu_controller_boards_hardware_status;

/// @brief Evidence strength for the claimed physical board identity.
typedef enum {
    /// @brief YAML identity is unverified.
    KCT_MCU_CONTROLLER_BOARDS_IDENTITY_CONFIGURED_ONLY = 0,
    /// @brief Application-specific, explicit probe agreed.
    KCT_MCU_CONTROLLER_BOARDS_IDENTITY_CONFIRMED,
    /// @brief Probe returned a different board identifier.
    KCT_MCU_CONTROLLER_BOARDS_IDENTITY_CONFLICT
} kct_mcu_controller_boards_identity_status;

/// @brief A structured comparison between configured expectations and detected
/// hardware.
typedef struct {
    /// @brief Overall result of testable requirements.
    kct_mcu_controller_boards_hardware_status status;
    /// @brief Board identity confidence.
    kct_mcu_controller_boards_identity_status identity_status;
    /// @brief Shared profile validation result.
    kct_device_configuration_validation_status profile_status;
    const char *selected_board_id; ///< Borrowed immutable YAML identifier.
    /// @brief Stable chip model string, or unavailable.
    const char *detected_chip_name;
    uint32_t required_flash_bytes; ///< Configured minimum flash, or zero.
    /// @brief Configured minimum usable PSRAM, or zero.
    uint32_t required_psram_bytes;
    /// @brief Physical flash measurement when available.
    uint32_t measured_flash_bytes;
    size_t accessible_psram_bytes; ///< Allocator-visible PSRAM only.
    /// @brief Whether the physical flash probe succeeded.
    bool flash_measurement_valid;
    /// @brief Primary chip is compatible with the YAML declaration.
    bool chip_matches;
    bool gpio_assignments_valid; ///< Shared GPIO validation accepted the board.
} kct_mcu_controller_boards_hardware_report;

/// @brief Typed optional board identifier probe, invoked only on explicit
/// request.
/// @details Read a provisioned ID or a board-specific peripheral. Never infer a
/// manufacturer's board solely from the chip model or factory MAC address.
/// @param reported_id Caller-owned output receiving a terminated identifier.
/// @param capacity Size of the supplied output array.
/// @return ESP_OK on confirmed ID or an ESP-IDF error when no ID can be proved.
typedef esp_err_t (*kct_mcu_controller_boards_identity_probe_function)(
    char *reported_id,
    size_t capacity);

/// @brief Holds the selected build-time board profile and detected
/// microcontroller snapshot.
typedef struct {
    /// @brief Selected controller-board profile.
    kct_mcu_controller_boards_model model;
    /// @brief Immutable generated GPIO mappings and profile data, not copied
    /// into RAM.
    const kct_device_configuration_mcu_controller_boards_build_configuration
        *profile;
    const char *device_id; ///< Stable YAML device identifier; static lifetime.
    /// @brief Human-readable YAML device name; static lifetime.
    const char *device_name;
    /// @brief Manufacturer from YAML, or an empty string when unspecified.
    const char *manufacturer;
    const char *device_model; ///< Manufacturer's model identifier from YAML.
    /// @brief Hardware revision from YAML, or an empty string when unspecified.
    const char *hardware_revision;
    /// @brief Declared chip family from YAML ("any" for generic profile).
    const char *microcontroller_chip;
    /// @brief Declared module from YAML, or an empty string when unspecified.
    const char *microcontroller_module;
    /// @brief Retained primary-chip measurements.
    kct_esp_microcontrollers_device_snapshot primary_microcontroller;
    /// @brief Optional caller-owned companion record; NULL by default.
    kct_esp_microcontrollers_device_snapshot *companion_storage;
    /// @brief Last companion detection result.
    kct_esp_microcontrollers_companion_search_status companion_search_status;
    /// @brief Error status reported by companion discovery.
    esp_err_t companion_detection_error;
    /// @brief Last profile comparison, including identity confidence.
    kct_mcu_controller_boards_hardware_report hardware_report;
    /// @brief Whether an external companion was required.
    bool companion_detection_required;
    bool companion_detection_attempted; ///< Whether discovery was attempted.
    bool companion_probe_ready; ///< Whether the companion transport was ready.
    /// @brief True only while the component is ready to accept operational API
    /// calls.
    bool initialized;
} kct_mcu_controller_boards;

///
/// Initialise the board from the per-device YAML selected at build time.
/// Set the CMake cache variable KCT_MCU_CONTROLLER_BOARDS_DEVICE to one of:
/// generic, espduino_s3, keyestudio_esp32_s3_pro, or guition_jc4827w543c.
/// The default is generic and does not identify the physical board.
/// Named ESP32-S3 profiles require an ESP32-S3 target. Use -1 for every
/// unavailable or undocumented pin in the device YAML.
///
/// @param board Caller-owned controller-board object populated from generated
/// build configuration.
/// @return ESP_OK on success, ESP_ERR_NOT_SUPPORTED for a chip/profile
/// mismatch, or an error code.
esp_err_t kct_mcu_controller_boards_initialize(kct_mcu_controller_boards
    *board);

/// @brief Initialise a board while optionally retaining a discovered companion
/// record.
/// @details The caller owns companion_storage for the entire board lifetime.
/// Pass NULL to save memory when companion details are not needed. No heap
/// allocation is performed. The normal initialise function is equivalent to
/// passing NULL.
esp_err_t kct_mcu_controller_boards_initialize_with_companion_storage(
    kct_mcu_controller_boards *board,
    kct_esp_microcontrollers_device_snapshot *companion_storage);

/// @brief Resolves a configured UNO-style digital pin to its ESP-IDF GPIO
/// number.
/// @param board Initialised board instance populated from the selected YAML.
/// @param digital_pin_number UNO-style digital pin index in the range D0
/// through D13.
/// @param gpio_number Output parameter that receives the resolved ESP-IDF GPIO
/// number.
/// @return ESP_OK on success; ESP_ERR_NOT_FOUND when the pin is unassigned;
/// otherwise an error code.
esp_err_t kct_mcu_controller_boards_get_digital_gpio(
    const kct_mcu_controller_boards *board,
    uint8_t digital_pin_number,
    gpio_num_t *gpio_number);

/// @brief Resolves a configured UNO-style analogue pin to its ESP-IDF GPIO
/// number.
/// @param board Initialised board instance populated from the selected YAML.
/// @param analog_pin_number UNO-style analogue pin index in the range A0
/// through A5.
/// @param gpio_number Output parameter that receives the resolved ESP-IDF GPIO
/// number.
/// @return ESP_OK on success; ESP_ERR_NOT_FOUND when the pin is unassigned;
/// otherwise an error code.
esp_err_t kct_mcu_controller_boards_get_analog_gpio(
    const kct_mcu_controller_boards *board,
    uint8_t analog_pin_number,
    gpio_num_t *gpio_number);

/// @brief Resolves a fixed onboard signal from the selected device YAML.
/// @param board Initialised controller-board instance.
/// @param fixed_gpio Named onboard signal to resolve.
/// @param gpio_number Output receiving the signal's ESP-IDF GPIO number.
/// @return ESP_OK on success or an ESP-IDF error code.
esp_err_t kct_mcu_controller_boards_get_fixed_gpio(
    const kct_mcu_controller_boards *board,
    kct_mcu_controller_boards_fixed_gpio fixed_gpio,
    gpio_num_t *gpio_number);

/// @brief Checks whether a GPIO number is within the range exposed by the
/// ESP-IDF target.
/// @param gpio_number Candidate GPIO number to check.
/// @return true when the number is non-negative and less than GPIO_NUM_MAX.
bool kct_mcu_controller_boards_gpio_number_is_valid(gpio_num_t gpio_number);

/// @brief Reconstruct a snapshot from the retained primary and optional
/// companion records.
/// @details Without caller-supplied companion_storage, a discovered companion
/// is not retained. The search status still describes the earlier discovery,
/// but
/// the returned detected count reflects only records actually available.
/// @param board Initialised controller-board instance.
/// @param microcontroller_snapshot Output structure receiving the primary and
/// optional companion records.
/// @return ESP_OK on success or an ESP-IDF error code when an argument or board
/// state is invalid.
esp_err_t kct_mcu_controller_boards_get_microcontroller_snapshot(
    const kct_mcu_controller_boards *board,
    kct_esp_microcontrollers_snapshot *microcontroller_snapshot);

/// @brief Compare a known primary-chip snapshot against the generated board
/// profile.
/// @details This does not verify the physical product identity or probe
/// peripheral buses.
/// @param snapshot Caller-supplied, detected hardware information.
/// @param report Caller-owned structured result.
/// @return ESP_OK when the report is populated; ESP_ERR_INVALID_ARG for null
/// arguments.
esp_err_t kct_mcu_controller_boards_verify_hardware(
    const kct_esp_microcontrollers_snapshot *snapshot,
    kct_mcu_controller_boards_hardware_report *report);

/// @brief Return the hardware comparison saved during board initialisation.
esp_err_t kct_mcu_controller_boards_get_hardware_report(
    const kct_mcu_controller_boards *board,
    kct_mcu_controller_boards_hardware_report *report);

/// @brief Explicitly verify a product identity using a trusted board-specific
/// probe.
/// @details Only a successful exact match provides identity evidence. No
/// automatic I2C, SPI, UART, GPIO or MAC probing takes place.
esp_err_t kct_mcu_controller_boards_verify_board_identity(
    kct_mcu_controller_boards *board,
    kct_mcu_controller_boards_identity_probe_function probe);

/// @brief Produce a compact diagnostic text that can be used beyond serial
/// logging.
esp_err_t kct_mcu_controller_boards_format_hardware_report(
    const kct_mcu_controller_boards_hardware_report *report,
    char *buffer,
    size_t capacity);

/// @brief Clear a board instance after the application has finished using it.
/// @details No physical pin ownership exists in this metadata component.
/// Companion storage is borrowed and is not modified or released.
/// @param board Board instance previously passed to initialise().
/// @return ESP_OK, or ESP_ERR_INVALID_ARG if board is NULL.
esp_err_t kct_mcu_controller_boards_deinitialize(kct_mcu_controller_boards
    *board);

/// @brief Obtain the selected immutable MCU-board YAML profile without copying
/// it.
/// @param board Initialised board instance.
/// @return Borrowed profile pointer, or NULL when no board is initialised.
const kct_device_configuration_mcu_controller_boards_build_configuration *
kct_mcu_controller_boards_get_configuration(const kct_mcu_controller_boards
    *board);

/// @brief Format selected board bus pins into a caller-owned string.
/// @details These are YAML declarations, not runtime reservations. SD card
/// uses its fixed GPIO mapping; other devices may share these bus pins.
esp_err_t kct_mcu_controller_boards_format_resources(
    const kct_mcu_controller_boards *board,
    char *buffer,
    size_t capacity);

// End of file.
