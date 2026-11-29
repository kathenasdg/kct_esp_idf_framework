///
/// @file kct_mcu_controller_boards.c
///
/// @brief Implements YAML-generated board-profile validation and GPIO lookup.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "kct_mcu_controller_boards.h"
#include "kct_device_configuration_mcu_controller_boards.h"
#include "kct_device_configuration_gpio.h"
#include "kct_device_configuration.h"

/// @brief Checks whether a GPIO value falls inside the GPIO range exposed by
/// the active ESP-IDF target.
bool kct_mcu_controller_boards_gpio_number_is_valid(gpio_num_t gpio_number)
{
    return gpio_number >= 0 && gpio_number < GPIO_NUM_MAX;
}

/// @brief Check an optional pin using the shared chip-specific GPIO policy.
static bool kct_mcu_controller_boards_optional_gpio_is_valid(
    gpio_num_t gpio_number,
    const char *microcontroller_chip)
{
    return kct_device_configuration_gpio_is_valid_for_chip(
        gpio_number, microcontroller_chip, false);
}

/// @brief Validates every logical, peripheral, and fixed onboard GPIO
/// assignment.
static bool kct_mcu_controller_boards_configuration_is_valid(
    const kct_device_configuration_mcu_controller_boards_build_configuration
        *configuration)
{
    size_t pin_index;

    for(pin_index = 0u;
         pin_index < KCT_MCU_CONTROLLER_BOARDS_DIGITAL_PIN_COUNT;
         pin_index++) {
        if(!kct_mcu_controller_boards_optional_gpio_is_valid(
                configuration->pin_mapping.digital_gpio_numbers[pin_index],
                configuration->microcontroller_chip)) {
            return false;
        }
    }

    for(pin_index = 0u;
         pin_index < KCT_MCU_CONTROLLER_BOARDS_ANALOG_PIN_COUNT;
         pin_index++) {
        if(!kct_mcu_controller_boards_optional_gpio_is_valid(
                configuration->pin_mapping.analog_gpio_numbers[pin_index],
                configuration->microcontroller_chip)) {
            return false;
        }
    }

    if(!kct_mcu_controller_boards_optional_gpio_is_valid(
            configuration->pin_mapping.i2c_data_gpio_number,
                configuration->microcontroller_chip) ||
        !kct_mcu_controller_boards_optional_gpio_is_valid(
            configuration->pin_mapping.i2c_clock_gpio_number,
                configuration->microcontroller_chip) ||
        !kct_mcu_controller_boards_optional_gpio_is_valid(
            configuration->pin_mapping.spi_chip_select_gpio_number,
                configuration->microcontroller_chip) ||
        !kct_mcu_controller_boards_optional_gpio_is_valid(
            configuration->pin_mapping.spi_clock_gpio_number,
                configuration->microcontroller_chip) ||
        !kct_mcu_controller_boards_optional_gpio_is_valid(
            configuration->pin_mapping.spi_controller_out_gpio_number,
                configuration->microcontroller_chip) ||
        !kct_mcu_controller_boards_optional_gpio_is_valid(
            configuration->pin_mapping.spi_controller_in_gpio_number,
                configuration->microcontroller_chip) ||
        !kct_mcu_controller_boards_optional_gpio_is_valid(
            configuration->pin_mapping.uart_transmit_gpio_number,
                configuration->microcontroller_chip) ||
        !kct_mcu_controller_boards_optional_gpio_is_valid(
            configuration->pin_mapping.uart_receive_gpio_number,
                configuration->microcontroller_chip) ||
        !kct_mcu_controller_boards_optional_gpio_is_valid(
            configuration->pin_mapping.onboard_led_gpio_number,
                configuration->microcontroller_chip)) {
        return false;
    }

    for(pin_index = 0u; pin_index < KCT_MCU_CONTROLLER_BOARDS_FIXED_GPIO_COUNT;
        pin_index++) {
        if(!kct_mcu_controller_boards_optional_gpio_is_valid(
                configuration->fixed_gpio_numbers[pin_index],
                configuration->microcontroller_chip)) {
            return false;
        }
    }

    return true;
}

/// @brief Evaluate all assigned GPIOs against real target pad availability.
/// @details Board header aliases and peripheral labels may intentionally refer
/// to the same physical pin; distinctness is checked by the profile-pair
/// validator.
static bool kct_mcu_controller_boards_runtime_gpio_is_valid(
    const kct_device_configuration_mcu_controller_boards_build_configuration
        *profile)
{
    const kct_mcu_controller_boards_pin_mapping *pins = &profile->pin_mapping;

    for(size_t index = 0u; index < KCT_MCU_CONTROLLER_BOARDS_DIGITAL_PIN_COUNT;
        index++) {
        if(pins->digital_gpio_numbers[index] >= 0 &&
            !kct_esp_microcontrollers_gpio_is_usable(
                pins->digital_gpio_numbers[index], false)) {
            return false;
        }
    }

    for(size_t index = 0u; index < KCT_MCU_CONTROLLER_BOARDS_ANALOG_PIN_COUNT;
        index++) {
        if(pins->analog_gpio_numbers[index] >= 0 &&
            !kct_esp_microcontrollers_gpio_is_usable(
                pins->analog_gpio_numbers[index], false)) {
            return false;
        }
    }

    const gpio_num_t output_pins[] = {
        pins->i2c_data_gpio_number,
        pins->i2c_clock_gpio_number,
        pins->spi_chip_select_gpio_number,
        pins->spi_clock_gpio_number,
        pins->spi_controller_out_gpio_number,
        pins->uart_transmit_gpio_number,
        pins->onboard_led_gpio_number
    };

    for(size_t index = 0u; index < sizeof(output_pins) /
        sizeof(output_pins[0]); index++) {
        if(output_pins[index] >= 0 &&
            !kct_esp_microcontrollers_gpio_is_usable(output_pins[index],
                true)) {
            return false;
        }
    }

    const gpio_num_t input_pins[] = {
        pins->spi_controller_in_gpio_number,
        pins->uart_receive_gpio_number
    };

    for(size_t index = 0u; index < sizeof(input_pins) / sizeof(input_pins[0]);
        index++) {
        if(input_pins[index] >= 0 &&
            !kct_esp_microcontrollers_gpio_is_usable(input_pins[index],
                false)) {
            return false;
        }
    }

    for(size_t index = 0u; index < KCT_MCU_CONTROLLER_BOARDS_FIXED_GPIO_COUNT;
        index++) {
        if(profile->fixed_gpio_numbers[index] >= 0 &&
            !kct_esp_microcontrollers_gpio_is_usable(
                profile->fixed_gpio_numbers[index], false)) {
            return false;
        }
    }

    return true;
}

/// @brief Cross-check physical resources against the YAML's explicitly stated
/// minima.
esp_err_t kct_mcu_controller_boards_verify_hardware(
    const kct_esp_microcontrollers_snapshot *snapshot,
    kct_mcu_controller_boards_hardware_report *report)
{
    if(snapshot == NULL || report == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    memset(report, 0, sizeof(*report));
    report->identity_status =
        KCT_MCU_CONTROLLER_BOARDS_IDENTITY_CONFIGURED_ONLY;
    report->status = KCT_MCU_CONTROLLER_BOARDS_HARDWARE_UNAVAILABLE;

    const kct_device_configuration_mcu_controller_boards_build_configuration
        *profile =
        kct_device_configuration_get_mcu_controller_boards_build_profile();

    if(profile == NULL) {
        report->status = KCT_MCU_CONTROLLER_BOARDS_HARDWARE_INCOMPLETE;
        report->profile_status = KCT_DEVICE_CONFIGURATION_INVALID_ARGUMENT;
        return ESP_OK;
    }

    report->selected_board_id = profile->device_id;
    report->required_flash_bytes = profile->minimum_flash_bytes;
    report->required_psram_bytes = profile->minimum_accessible_psram_bytes;

    if(!snapshot->primary_microcontroller.detected ||
        (snapshot->primary_microcontroller.valid_information_flags &
         KCT_ESP_MICROCONTROLLERS_INFORMATION_CHIP_MODEL) == 0u) {
        return ESP_OK;
    }

    const kct_esp_microcontrollers_device_snapshot *primary =
        &snapshot->primary_microcontroller;
    report->detected_chip_name =
        kct_esp_microcontrollers_get_model_name(primary->chip_model);
    report->chip_matches = kct_device_configuration_chip_is_compatible(
        profile->microcontroller_chip, report->detected_chip_name);
    report->profile_status =
        kct_device_configuration_validate_mcu_board_profile(
        profile, report->detected_chip_name);
    report->gpio_assignments_valid =
        kct_mcu_controller_boards_configuration_is_valid(profile) &&
        kct_mcu_controller_boards_runtime_gpio_is_valid(profile);

    // Validate the complete integrated display/board pair when both refer to
    // the same named physical product. A generic display remains unspecified.
    const kct_device_configuration_active_profiles *profiles =
        kct_device_configuration_get_profiles();

    if(profiles != NULL && profiles->display != NULL &&
        profiles->display->integrated_main_controller &&
        profiles->display->device_id != NULL &&
        strcmp(profiles->display->device_id, "generic") != 0 &&
        profile->board_model != KCT_MCU_CONTROLLER_BOARDS_MODEL_GENERIC) {
        kct_device_configuration_validation_status pair_status =
            kct_device_configuration_validate_profiles(profiles,
                report->detected_chip_name);

        if(pair_status != KCT_DEVICE_CONFIGURATION_VALID) {
            report->profile_status = pair_status;
        }
    }

    report->measured_flash_bytes = primary->memory.physical_flash_bytes;
    report->flash_measurement_valid = primary->memory.physical_flash_size_valid;
    report->accessible_psram_bytes = primary->memory.psram_accessible_bytes;

    if(!report->chip_matches || !report->gpio_assignments_valid ||
        (report->profile_status != KCT_DEVICE_CONFIGURATION_VALID &&
         report->profile_status != KCT_DEVICE_CONFIGURATION_INCOMPLETE)) {
        report->status = KCT_MCU_CONTROLLER_BOARDS_HARDWARE_INCOMPATIBLE;
        return ESP_OK;
    }

    if((profile->minimum_flash_bytes > 0u && report->flash_measurement_valid &&
        report->measured_flash_bytes < profile->minimum_flash_bytes) ||
       (profile->minimum_accessible_psram_bytes > 0u &&
        (primary->valid_information_flags &
            KCT_ESP_MICROCONTROLLERS_INFORMATION_MEMORY) != 0u &&
        report->accessible_psram_bytes <
            profile->minimum_accessible_psram_bytes)) {
        report->status = KCT_MCU_CONTROLLER_BOARDS_HARDWARE_INCOMPATIBLE;
        return ESP_OK;
    }

    if(report->profile_status == KCT_DEVICE_CONFIGURATION_INCOMPLETE ||
       (profile->minimum_flash_bytes > 0u && !report->flash_measurement_valid)
           ||
       (profile->minimum_accessible_psram_bytes > 0u &&
        (primary->valid_information_flags &
            KCT_ESP_MICROCONTROLLERS_INFORMATION_MEMORY) == 0u)) {
        report->status = KCT_MCU_CONTROLLER_BOARDS_HARDWARE_INCOMPLETE;
        return ESP_OK;
    }

    report->status = KCT_MCU_CONTROLLER_BOARDS_HARDWARE_COMPATIBLE;

    return ESP_OK;
}

/// @brief Obtain the stored comparison without reprobing the physical hardware.
esp_err_t kct_mcu_controller_boards_get_hardware_report(
    const kct_mcu_controller_boards *board,
    kct_mcu_controller_boards_hardware_report *report)
{
    if(board == NULL || report == NULL || !board->initialized) {
        return ESP_ERR_INVALID_ARG;
    }

    *report = board->hardware_report;

    return ESP_OK;
}

/// @brief Allow a trusted, explicit board-ID probe to strengthen identity
/// evidence.
esp_err_t kct_mcu_controller_boards_verify_board_identity(
    kct_mcu_controller_boards *board,
    kct_mcu_controller_boards_identity_probe_function probe)
{
    if(board == NULL || !board->initialized || probe == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    char actual_id[96] = {0};
    esp_err_t result = probe(actual_id, sizeof(actual_id));
    if(result != ESP_OK) {
        return result;
    }

    if(actual_id[0] == '\0' || actual_id[sizeof(actual_id) - 1u] != '\0') {
        return ESP_ERR_INVALID_RESPONSE;
    }

    if(strcmp(actual_id, board->device_id) != 0) {
        board->hardware_report.identity_status =
            KCT_MCU_CONTROLLER_BOARDS_IDENTITY_CONFLICT;
        board->hardware_report.status =
            KCT_MCU_CONTROLLER_BOARDS_HARDWARE_INCOMPATIBLE;
        return ESP_ERR_NOT_SUPPORTED;
    }

    if(board->hardware_report.identity_status ==
        KCT_MCU_CONTROLLER_BOARDS_IDENTITY_CONFLICT) {
        // A newer, trusted identity observation supersedes the previous one.
        // Re-evaluate the independent chip/memory checks before clearing any
        // incompatible status; a new identity never bypasses hardware checks.
        kct_mcu_controller_boards_hardware_report refreshed_report;
        kct_esp_microcontrollers_snapshot current_snapshot;
        if(kct_mcu_controller_boards_get_microcontroller_snapshot(
                board, &current_snapshot) != ESP_OK) {
            return ESP_ERR_INVALID_STATE;
        }

        if(kct_mcu_controller_boards_verify_hardware(
                &current_snapshot, &refreshed_report) == ESP_OK) {
            board->hardware_report = refreshed_report;
        }
    }

    board->hardware_report.identity_status =
        KCT_MCU_CONTROLLER_BOARDS_IDENTITY_CONFIRMED;

    return ESP_OK;
}

/// @brief Format a short result without conflating silicon compatibility with
/// board identity.
esp_err_t kct_mcu_controller_boards_format_hardware_report(
    const kct_mcu_controller_boards_hardware_report *report,
    char *buffer,
    size_t capacity)
{
    if(report == NULL || buffer == NULL || capacity == 0u) {
        return ESP_ERR_INVALID_ARG;
    }

    const char *status = "unavailable";
    switch(report->status) {
        case KCT_MCU_CONTROLLER_BOARDS_HARDWARE_COMPATIBLE: status =
            "compatible"; break;
        case KCT_MCU_CONTROLLER_BOARDS_HARDWARE_INCOMPATIBLE: status =
            "incompatible"; break;
        case KCT_MCU_CONTROLLER_BOARDS_HARDWARE_INCOMPLETE: status =
            "incomplete"; break;
        case KCT_MCU_CONTROLLER_BOARDS_HARDWARE_UNAVAILABLE: break;
    }

    const char *identity = "configured only";
    if(report->identity_status == KCT_MCU_CONTROLLER_BOARDS_IDENTITY_CONFIRMED)
        {
        identity = "confirmed by explicit probe";
    } else if(report->identity_status ==
        KCT_MCU_CONTROLLER_BOARDS_IDENTITY_CONFLICT) {
        identity = "probe mismatch";
    }

    int length = snprintf(buffer, capacity,
        "Board profile: %s; chip: %s; hardware: %s; board identity: %s; "
        "flash: %" PRIu32 " bytes (%s); accessible PSRAM: %zu bytes",
        report->selected_board_id != NULL ? report->selected_board_id :
            "unavailable",
        report->detected_chip_name != NULL ? report->detected_chip_name :
            "unavailable",
        status, identity, report->measured_flash_bytes,
        report->flash_measurement_valid ? "measured" : "unknown",
        report->accessible_psram_bytes);

    if(length < 0) {
        return ESP_ERR_INVALID_SIZE;
    }

    const size_t written_length = length;

    return written_length >= capacity ? ESP_ERR_INVALID_SIZE : ESP_OK;
}

/// @brief Initialises the caller-owned board from the selected YAML-generated
/// build configuration.
esp_err_t kct_mcu_controller_boards_initialize_with_companion_storage(
    kct_mcu_controller_boards *board,
    kct_esp_microcontrollers_device_snapshot *companion_storage)
{
    if(board == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    memset(board, 0, sizeof(*board));
    const kct_device_configuration_mcu_controller_boards_build_configuration
        *profile =
        kct_device_configuration_get_mcu_controller_boards_build_profile();
    if(profile == NULL || profile->device_id == NULL ||
        profile->device_name == NULL ||
        profile->microcontroller_chip == NULL ||
        !kct_mcu_controller_boards_configuration_is_valid(profile)) {
        return ESP_ERR_INVALID_ARG;
    }

    kct_esp_microcontrollers_snapshot microcontroller_snapshot;
    esp_err_t detection_result =
        kct_esp_microcontrollers_detect(&microcontroller_snapshot);
    if(detection_result != ESP_OK) {
        return detection_result;
    }

    kct_mcu_controller_boards_hardware_report verification;
    esp_err_t verification_result = kct_mcu_controller_boards_verify_hardware(
        &microcontroller_snapshot, &verification);

    if(verification_result != ESP_OK) {
        return verification_result;
    }

    if(verification.status == KCT_MCU_CONTROLLER_BOARDS_HARDWARE_INCOMPATIBLE) {
        return ESP_ERR_NOT_SUPPORTED;
    }

    if(verification.status == KCT_MCU_CONTROLLER_BOARDS_HARDWARE_UNAVAILABLE) {
        return ESP_ERR_INVALID_STATE;
    }

    board->model = profile->board_model;
    board->profile = profile;
    board->device_id = profile->device_id;
    board->device_name = profile->device_name;
    board->manufacturer = profile->manufacturer;
    board->device_model = profile->device_model;
    board->hardware_revision = profile->hardware_revision;
    board->microcontroller_chip = profile->microcontroller_chip;
    board->microcontroller_module = profile->microcontroller_module;
    board->primary_microcontroller =
        microcontroller_snapshot.primary_microcontroller;
    board->companion_storage = companion_storage;
    board->companion_search_status =
        microcontroller_snapshot.companion_search_status;
    board->companion_detection_error =
        microcontroller_snapshot.companion_detection_error;
    board->companion_detection_required =
        microcontroller_snapshot.companion_detection_required;
    board->companion_detection_attempted =
        microcontroller_snapshot.companion_detection_attempted;
    board->companion_probe_ready =
        microcontroller_snapshot.companion_probe_ready;

    if(companion_storage != NULL) {
        *companion_storage = microcontroller_snapshot.companion_microcontroller;
    }

    board->hardware_report = verification;
    board->initialized = true;

    return ESP_OK;
}

/// @brief Initialise without retaining the optional companion-chip record.
esp_err_t kct_mcu_controller_boards_initialize(kct_mcu_controller_boards *board)
{
    return kct_mcu_controller_boards_initialize_with_companion_storage(board,
        NULL);
}

/// @brief Resolves one UNO-style digital pin to its configured ESP-IDF GPIO
/// number.
esp_err_t kct_mcu_controller_boards_get_digital_gpio(
    const kct_mcu_controller_boards *board,
    uint8_t digital_pin_number,
    gpio_num_t *gpio_number)
{

    if(board == NULL || !board->initialized || gpio_number == NULL ||
        digital_pin_number >= KCT_MCU_CONTROLLER_BOARDS_DIGITAL_PIN_COUNT) {
        return ESP_ERR_INVALID_ARG;
    }

    gpio_num_t mapped_gpio_number =
        board->profile->pin_mapping.digital_gpio_numbers[digital_pin_number];
    if(mapped_gpio_number < 0) {
        return ESP_ERR_NOT_FOUND;
    }

    *gpio_number = mapped_gpio_number;

    return ESP_OK;
}

/// @brief Resolves one UNO-style analogue pin to its configured ESP-IDF GPIO
/// number.
esp_err_t kct_mcu_controller_boards_get_analog_gpio(
    const kct_mcu_controller_boards *board,
    uint8_t analog_pin_number,
    gpio_num_t *gpio_number)
{
    if(board == NULL || !board->initialized || gpio_number == NULL ||
        analog_pin_number >= KCT_MCU_CONTROLLER_BOARDS_ANALOG_PIN_COUNT) {
        return ESP_ERR_INVALID_ARG;
    }

    gpio_num_t mapped_gpio_number =
        board->profile->pin_mapping.analog_gpio_numbers[analog_pin_number];
    if(mapped_gpio_number < 0) {
        return ESP_ERR_NOT_FOUND;
    }

    *gpio_number = mapped_gpio_number;

    return ESP_OK;
}

/// @brief Resolves a fixed onboard GPIO from the selected device YAML.
esp_err_t kct_mcu_controller_boards_get_fixed_gpio(
    const kct_mcu_controller_boards *board,
    kct_mcu_controller_boards_fixed_gpio fixed_gpio,
    gpio_num_t *gpio_number)
{
    if(board == NULL || !board->initialized || gpio_number == NULL ||
        fixed_gpio < 0 ||
        fixed_gpio >= KCT_MCU_CONTROLLER_BOARDS_FIXED_GPIO_COUNT) {
        return ESP_ERR_INVALID_ARG;
    }

    gpio_num_t mapped_gpio_number =
        board->profile->fixed_gpio_numbers[fixed_gpio];
    if(mapped_gpio_number < 0) {
        return ESP_ERR_NOT_FOUND;
    }

    *gpio_number = mapped_gpio_number;

    return ESP_OK;
}

/// @brief Reconstructs a microcontroller snapshot from retained primary and
/// optional companion data.
/// @details Without an optional companion output record the returned snapshot
/// contains only the primary processor, even if a companion was discovered.
esp_err_t kct_mcu_controller_boards_get_microcontroller_snapshot(
    const kct_mcu_controller_boards *board,
    kct_esp_microcontrollers_snapshot *microcontroller_snapshot)
{
    if(board == NULL || !board->initialized || microcontroller_snapshot ==
        NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    memset(microcontroller_snapshot, 0, sizeof(*microcontroller_snapshot));
    microcontroller_snapshot->primary_microcontroller =
        board->primary_microcontroller;
    microcontroller_snapshot->companion_search_status =
        board->companion_search_status;
    microcontroller_snapshot->companion_detection_error =
        board->companion_detection_error;
    microcontroller_snapshot->companion_detection_required =
        board->companion_detection_required;
    microcontroller_snapshot->companion_detection_attempted =
        board->companion_detection_attempted;
    microcontroller_snapshot->companion_probe_ready =
        board->companion_probe_ready;
    microcontroller_snapshot->detected_microcontroller_count = 1u;
    microcontroller_snapshot->has_single_core_microcontroller =
        board->primary_microcontroller.processor_core_count < 2u;

    if(board->companion_storage != NULL && board->companion_storage->detected) {
        microcontroller_snapshot->companion_microcontroller =
            *board->companion_storage;
        microcontroller_snapshot->detected_microcontroller_count = 2u;
        if(board->companion_storage->processor_core_count < 2u) {
            microcontroller_snapshot->has_single_core_microcontroller = true;
        }
    }

    return ESP_OK;
}

/// @brief Clear application-owned board metadata without releasing borrowed
/// resources.
esp_err_t kct_mcu_controller_boards_deinitialize(kct_mcu_controller_boards
    *board)
{
    if(board == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    memset(board, 0, sizeof(*board));

    return ESP_OK;
}

/// @brief Return the unchanged generated profile selected at build time.
const kct_device_configuration_mcu_controller_boards_build_configuration *
kct_mcu_controller_boards_get_configuration(const kct_mcu_controller_boards
    *board)
{
    if(board == NULL || !board->initialized) {
        return NULL;
    }

    return board->profile;
}

/// @brief Inspect selected GPIO resources without reprobing hardware.
esp_err_t kct_mcu_controller_boards_format_resources(
    const kct_mcu_controller_boards *board,
    char *buffer,
    size_t capacity)
{
    if(board == NULL || !board->initialized || board->profile == NULL ||
        buffer == NULL || capacity == 0u) {
        return ESP_ERR_INVALID_ARG;
    }

    const kct_mcu_controller_boards_pin_mapping *pins =
        &board->profile->pin_mapping;
    const gpio_num_t *fixed = board->profile->fixed_gpio_numbers;

    int length = snprintf(buffer, capacity,
        "I2C SDA=%d SCL=%d; SPI CS=%d SCK=%d MOSI=%d MISO=%d; "
        "SD CS=%d SCK=%d MOSI=%d MISO=%d",
        pins->i2c_data_gpio_number,
        pins->i2c_clock_gpio_number,
        pins->spi_chip_select_gpio_number,
        pins->spi_clock_gpio_number,
        pins->spi_controller_out_gpio_number,
        pins->spi_controller_in_gpio_number,
        fixed[KCT_MCU_CONTROLLER_BOARDS_FIXED_GPIO_SD_CARD_CHIP_SELECT],
        fixed[KCT_MCU_CONTROLLER_BOARDS_FIXED_GPIO_SD_CARD_CLOCK],
        fixed[KCT_MCU_CONTROLLER_BOARDS_FIXED_GPIO_SD_CARD_COMMAND],
        fixed[KCT_MCU_CONTROLLER_BOARDS_FIXED_GPIO_SD_CARD_DATA_ZERO]);

    if(length < 0) {
        return ESP_FAIL;
    }

    size_t required = length;

    return required < capacity ? ESP_OK : ESP_ERR_INVALID_SIZE;
}

// End of file.
