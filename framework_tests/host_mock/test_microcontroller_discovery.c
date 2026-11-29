///
/// @file test_microcontroller_discovery.c
///
/// @brief Exercise hardware discovery, resource verification and explicit
/// probes.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

// Simulate device capabilities, heap pools and optional companion discovery.
// Verify that failures cannot produce partially accepted board identities.
// The discovery and board-verification implementations run unchanged while
// ESP-IDF chip, heap and flash enquiries are controlled. Snapshot counters
// protect identity, optional-device and memory-checkpoint behaviour.

#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "esp_flash.h"
#include "esp_heap_caps.h"

#include "kct_esp_microcontrollers.h"
#include "kct_mcu_controller_boards.h"

/// @details Provide a stable error label for diagnostic paths.
const char *esp_err_to_name(esp_err_t code)
{
    return code == ESP_OK ? "ESP_OK" : "ESP_FAIL";
}

// Heap and chip identities are independent, controllable inputs.
static uint32_t mock_free_heap = 340000u;
static uint32_t mock_physical_flash = 4194304u;
static uint32_t mock_configured_flash = 4194304u;
static size_t mock_usable_psram = 8388608u;
static size_t mock_internal_free = 256000u;
static size_t mock_dma_free = 128000u;
static bool mock_flash_probe_succeeds = true;
static bool mock_probe_returns_incomplete;
static bool mock_probe_returns_not_found;
static int mock_probe_attempts;
static esp_chip_info_t mock_chip = {
    .model = CHIP_ESP32S3,
    .features = CHIP_FEATURE_WIFI_BGN | CHIP_FEATURE_BLE,
    .revision = 3u,
    .cores = 2u
};

/// @brief Copy the simulated primary chip identity into a caller-owned record.
/// @details Return selected chip identity and feature bits without reading
/// ESP32 registers.
void esp_chip_info(esp_chip_info_t *information)
{
    *information = mock_chip;
}

/// @details Supply a simulated free heap for the snapshot and checkpoint APIs.
uint32_t esp_get_free_heap_size(void)
{
    return mock_free_heap;
}

/// @details Expose a separate low-water mark for previous memory pressure.
uint32_t esp_get_minimum_free_heap_size(void)
{
    return mock_free_heap / 2u;
}

/// @details Return a chosen physical flash capacity for discovery.
esp_err_t esp_flash_get_physical_size(esp_flash_t *chip
    __attribute__((unused)), uint32_t *size)
{
    if(!mock_flash_probe_succeeds) {
        return ESP_FAIL;
    }

    *size = mock_physical_flash;
    return ESP_OK;
}

/// @details Serve the flash-size check through the expected ESP-IDF entry
/// point.
esp_err_t esp_flash_get_size(esp_flash_t *chip __attribute__((unused)),
    uint32_t *size)
{
    *size = mock_configured_flash;
    return ESP_OK;
}

/// @brief Return the heap capacity associated with the requested capability
/// bits.
/// @details Make internal and external memory capability totals controllable.
size_t heap_caps_get_total_size(uint32_t caps)
{
    return (caps & MALLOC_CAP_SPIRAM) != 0u ? mock_usable_psram : 512000u;
}

/// @details Give each memory class its own available byte count.
size_t heap_caps_get_free_size(uint32_t caps)
{
    if((caps & MALLOC_CAP_SPIRAM) != 0u) {
        return mock_usable_psram / 2u;
    }

    return (caps & MALLOC_CAP_DMA) != 0u ? mock_dma_free : mock_internal_free;
}

/// @details Model recorded minimum free bytes per memory class.
size_t heap_caps_get_minimum_free_size(uint32_t caps)
{
    return heap_caps_get_free_size(caps) / 2u;
}

/// @details Report contiguous allocation size independently from aggregate free
/// memory.
size_t heap_caps_get_largest_free_block(uint32_t caps)
{
    return heap_caps_get_free_size(caps) / 2u;
}

/// @brief Supply a remote identity only when a transport probe is invoked.
/// @details Simulate an optional attached companion device under caller
/// control.
static esp_err_t companion_probe(kct_esp_microcontrollers_device_snapshot
    *companion)
{
    mock_probe_attempts++;
    if(mock_probe_returns_not_found) {
        return ESP_ERR_NOT_FOUND;
    }

    if(mock_probe_returns_incomplete) {
        return ESP_OK;
    }

    companion->chip_model = CHIP_ESP32C6;
    companion->processor_core_count = 1u;
    companion->available_feature_flags = KCT_ESP_MICROCONTROLLERS_FEATURE_WIFI;
    companion->valid_information_flags =
        KCT_ESP_MICROCONTROLLERS_INFORMATION_CHIP_MODEL |
        KCT_ESP_MICROCONTROLLERS_INFORMATION_PROCESSOR_CORE_COUNT |
        KCT_ESP_MICROCONTROLLERS_INFORMATION_AVAILABLE_FEATURE_FLAGS;
    return ESP_OK;
}

/// @details Return a matching identity for board-verification success.
static esp_err_t matching_board_probe(char *id, size_t capacity)
{
    if(capacity < sizeof("guition_jc4827w543c")) {
        return ESP_ERR_INVALID_SIZE;
    }
    memcpy(id, "guition_jc4827w543c", sizeof("guition_jc4827w543c"));
    return ESP_OK;
}

/// @details Return a conflicting identity to exercise the mismatch path.
static esp_err_t conflicting_board_probe(char *id, size_t capacity)
{
    if(capacity < sizeof("espduino_s3")) {
        return ESP_ERR_INVALID_SIZE;
    }
    memcpy(id, "espduino_s3", sizeof("espduino_s3"));
    return ESP_OK;
}

/// @brief Confirm that ESP-IDF feature flags override model-name assumptions.
// Primary and companion responses are independent test fixtures.
/// @details Check copied feature flags, measured heap categories and
/// missing-capability behaviour.
static void test_primary_capabilities_and_memory(void)
{
    // Report the primary chip and available memory using
    // independent injected totals and free-space values.
    kct_esp_microcontrollers_snapshot snapshot;
    assert(kct_esp_microcontrollers_detect(&snapshot) == ESP_OK);
    assert(snapshot.primary_microcontroller.chip_model == CHIP_ESP32S3);
    assert(snapshot.primary_microcontroller.available_feature_flags ==
           (KCT_ESP_MICROCONTROLLERS_FEATURE_WIFI |
            KCT_ESP_MICROCONTROLLERS_FEATURE_BLUETOOTH_LOW_ENERGY));
    assert(snapshot.primary_microcontroller.feature_source ==
           KCT_ESP_MICROCONTROLLERS_FEATURE_SOURCE_ESP_IDF);
    assert(kct_esp_microcontrollers_get_capability_status(
               &snapshot.primary_microcontroller,
                   KCT_ESP_MICROCONTROLLERS_FEATURE_WIFI) ==
           KCT_ESP_MICROCONTROLLERS_CAPABILITY_AVAILABLE);
    assert(kct_esp_microcontrollers_get_capability_status(
               &snapshot.primary_microcontroller,
                   KCT_ESP_MICROCONTROLLERS_FEATURE_BLUETOOTH_CLASSIC) ==
           KCT_ESP_MICROCONTROLLERS_CAPABILITY_UNAVAILABLE);
    assert(kct_esp_microcontrollers_enable_feature(
        &snapshot.primary_microcontroller,
               KCT_ESP_MICROCONTROLLERS_FEATURE_WIFI) == ESP_OK);
    assert(kct_esp_microcontrollers_get_capability_status(
               &snapshot.primary_microcontroller,
                   KCT_ESP_MICROCONTROLLERS_FEATURE_WIFI) ==
           KCT_ESP_MICROCONTROLLERS_CAPABILITY_RECORDED_ENABLED);

    kct_esp_microcontrollers_memory_information memory;
    assert(kct_esp_microcontrollers_get_memory_information(&snapshot,
        &memory) == ESP_OK);
    assert(memory.physical_flash_size_valid);
    assert(memory.configured_flash_size_valid);
    assert(memory.physical_flash_bytes == 4194304u);
    assert(memory.psram_accessible_bytes == 8388608u);
    assert(memory.internal_largest_block_bytes == 128000u);

    mock_free_heap = 280000u;
    assert(kct_esp_microcontrollers_refresh_runtime_information(&snapshot) ==
        ESP_OK);
    assert(snapshot.primary_microcontroller.free_heap_bytes == 280000u);
    assert(snapshot.primary_microcontroller.enabled_feature_flags ==
           KCT_ESP_MICROCONTROLLERS_FEATURE_WIFI);

    char text[256];
    assert(kct_esp_microcontrollers_format_diagnostic(&snapshot, text,
        sizeof(text)) == ESP_OK);
    assert(strstr(text, "ESP32-S3") != NULL);
    assert(kct_esp_microcontrollers_format_diagnostic(&snapshot, text, 4u) ==
        ESP_ERR_INVALID_SIZE);

    // An unknown flash size is incomplete evidence, not compatibility.
    mock_flash_probe_succeeds = false;
    assert(kct_esp_microcontrollers_detect(&snapshot) == ESP_OK);
    assert(!snapshot.primary_microcontroller.memory.physical_flash_size_valid);
    mock_flash_probe_succeeds = true;
}

/// @brief Check that explicit readiness protects all companion transports.
/// @details Check absent, present and failed companion probes without changing
/// the primary chip.
static void test_companion_lifecycle(void)
{
    // An optional external controller may be discovered,
    // disconnected or fail without corrupting primary state.
    kct_esp_microcontrollers_snapshot snapshot;
    mock_probe_attempts = 0;
    assert(kct_esp_microcontrollers_register_companion_probe(companion_probe)
        == ESP_OK);
    assert(kct_esp_microcontrollers_detect(&snapshot) == ESP_OK);
    assert(snapshot.companion_search_status ==
           KCT_ESP_MICROCONTROLLERS_COMPANION_SEARCH_NOT_READY);
    assert(!snapshot.companion_detection_attempted);
    assert(mock_probe_attempts == 0);

    assert(kct_esp_microcontrollers_set_companion_probe_ready(true) == ESP_OK);
    assert(kct_esp_microcontrollers_search_for_companion(&snapshot) == ESP_OK);
    assert(snapshot.companion_microcontroller.detected);
    assert(snapshot.detected_microcontroller_count == 2u);
    assert(snapshot.has_single_core_microcontroller);
    assert(mock_probe_attempts == 1);
    assert(snapshot.companion_microcontroller.feature_source ==
           KCT_ESP_MICROCONTROLLERS_FEATURE_SOURCE_COMPANION_REPORT);

    mock_probe_returns_incomplete = true;
    assert(kct_esp_microcontrollers_search_for_companion(&snapshot) ==
        ESP_ERR_INVALID_RESPONSE);
    assert(snapshot.detected_microcontroller_count == 1u);
    assert(snapshot.primary_microcontroller.detected);
    mock_probe_returns_incomplete = false;

    mock_probe_returns_not_found = true;
    assert(kct_esp_microcontrollers_search_for_companion(&snapshot) ==
        ESP_ERR_NOT_FOUND);
    assert(snapshot.companion_search_status ==
           KCT_ESP_MICROCONTROLLERS_COMPANION_SEARCH_NOT_FOUND);
    mock_probe_returns_not_found = false;

    assert(kct_esp_microcontrollers_unregister_companion_probe() == ESP_OK);
    assert(kct_esp_microcontrollers_set_companion_probe_ready(true) ==
        ESP_ERR_INVALID_STATE);

    mock_chip.model = CHIP_ESP32P4;
    mock_chip.features = 0u;
    assert(kct_esp_microcontrollers_detect(&snapshot) == ESP_OK);
    assert(snapshot.companion_detection_required);
    assert(snapshot.companion_search_status ==
           KCT_ESP_MICROCONTROLLERS_COMPANION_SEARCH_NOT_CONFIGURED);
    mock_chip.model = CHIP_ESP32S3;
    mock_chip.features = CHIP_FEATURE_WIFI_BGN | CHIP_FEATURE_BLE;
}

/// @brief Compare chip, PSRAM, flash and board identity without bus probes.
/// @details A selected board identity must be checked against the discovered
/// target, not assumed.
static void test_board_verification(void)
{
    // Cross-check discovered capabilities with the board
    // identity declared by the active profile.
    kct_esp_microcontrollers_snapshot snapshot;
    kct_mcu_controller_boards_hardware_report report;
    assert(kct_esp_microcontrollers_detect(&snapshot) == ESP_OK);
    assert(kct_mcu_controller_boards_verify_hardware(&snapshot, &report) ==
        ESP_OK);
    assert(report.status == KCT_MCU_CONTROLLER_BOARDS_HARDWARE_COMPATIBLE);
    assert(report.identity_status ==
        KCT_MCU_CONTROLLER_BOARDS_IDENTITY_CONFIGURED_ONLY);
    assert(report.gpio_assignments_valid);
    assert(report.chip_matches);

    // Insufficient flash must reject an otherwise recognised board.
    mock_physical_flash = 2097152u;
    assert(kct_esp_microcontrollers_detect(&snapshot) == ESP_OK);
    assert(kct_mcu_controller_boards_verify_hardware(&snapshot, &report) ==
        ESP_OK);
    assert(report.status == KCT_MCU_CONTROLLER_BOARDS_HARDWARE_INCOMPATIBLE);
    mock_physical_flash = 4194304u;

    // Internal heap availability cannot substitute for required PSRAM.
    mock_usable_psram = 0u;
    assert(kct_esp_microcontrollers_detect(&snapshot) == ESP_OK);
    assert(kct_mcu_controller_boards_verify_hardware(&snapshot, &report) ==
        ESP_OK);
    assert(report.status == KCT_MCU_CONTROLLER_BOARDS_HARDWARE_INCOMPATIBLE);
    mock_usable_psram = 8388608u;

    mock_flash_probe_succeeds = false;
    assert(kct_esp_microcontrollers_detect(&snapshot) == ESP_OK);
    assert(kct_mcu_controller_boards_verify_hardware(&snapshot, &report) ==
        ESP_OK);
    assert(report.status == KCT_MCU_CONTROLLER_BOARDS_HARDWARE_INCOMPLETE);
    mock_flash_probe_succeeds = true;

    mock_chip.model = CHIP_ESP32C6;
    assert(kct_esp_microcontrollers_detect(&snapshot) == ESP_OK);
    assert(kct_mcu_controller_boards_verify_hardware(&snapshot, &report) ==
        ESP_OK);
    assert(report.status == KCT_MCU_CONTROLLER_BOARDS_HARDWARE_INCOMPATIBLE);
    mock_chip.model = CHIP_ESP32S3;

    kct_mcu_controller_boards board;
    assert(kct_mcu_controller_boards_initialize(&board) == ESP_OK);

    // GPIO data is borrowed from immutable generated firmware configuration.
    const kct_device_configuration_mcu_controller_boards_build_configuration
        *profile =
        kct_device_configuration_get_mcu_controller_boards_build_profile();
    // Runtime objects borrow the immutable generated profile.
    assert(board.profile == profile);
    gpio_num_t gpio_number = GPIO_NUM_NC;
    assert(kct_mcu_controller_boards_get_fixed_gpio(
               &board, KCT_MCU_CONTROLLER_BOARDS_FIXED_GPIO_USB_DATA_PLUS,
               &gpio_number) == ESP_OK);
    assert(gpio_number == profile->fixed_gpio_numbers[
        KCT_MCU_CONTROLLER_BOARDS_FIXED_GPIO_USB_DATA_PLUS]);

    // The ordinary initializer retains no companion record or heap allocation.
    assert(board.companion_storage == NULL);
    kct_esp_microcontrollers_snapshot retained;
    assert(kct_mcu_controller_boards_get_microcontroller_snapshot(&board,
        &retained) == ESP_OK);
    assert(retained.detected_microcontroller_count == 1u);
    assert(retained.primary_microcontroller.detected);

    assert(kct_mcu_controller_boards_get_hardware_report(&board, &report) ==
        ESP_OK);
    assert(report.identity_status ==
        KCT_MCU_CONTROLLER_BOARDS_IDENTITY_CONFIGURED_ONLY);
    assert(kct_mcu_controller_boards_verify_board_identity(&board,
        matching_board_probe) == ESP_OK);
    assert(board.hardware_report.identity_status ==
        KCT_MCU_CONTROLLER_BOARDS_IDENTITY_CONFIRMED);
    assert(kct_mcu_controller_boards_verify_board_identity(&board,
        conflicting_board_probe) ==
           ESP_ERR_NOT_SUPPORTED);
    assert(board.hardware_report.identity_status ==
        KCT_MCU_CONTROLLER_BOARDS_IDENTITY_CONFLICT);

    // A newer matching observation must clear only the previous identity
    // conflict.
    assert(kct_mcu_controller_boards_verify_board_identity(&board,
        matching_board_probe) == ESP_OK);
    assert(board.hardware_report.status ==
        KCT_MCU_CONTROLLER_BOARDS_HARDWARE_COMPATIBLE);
    assert(board.hardware_report.identity_status ==
        KCT_MCU_CONTROLLER_BOARDS_IDENTITY_CONFIRMED);
    assert(kct_mcu_controller_boards_verify_board_identity(&board,
        conflicting_board_probe) ==
           ESP_ERR_NOT_SUPPORTED);

    assert(!kct_esp_microcontrollers_gpio_is_usable(23, true));
    assert(!kct_esp_microcontrollers_gpio_is_usable(46, true));
    assert(kct_esp_microcontrollers_gpio_is_usable(46, false));

    char text[256];
    assert(kct_mcu_controller_boards_format_hardware_report(
               &board.hardware_report, text, sizeof(text)) == ESP_OK);
    assert(strstr(text, "probe mismatch") != NULL);
}

/// @brief Optional companion information requires caller-owned storage, not
/// heap memory.
/// @details Optional companion storage must never become a compulsory primary
/// feature.
static void test_board_optional_companion_storage(void)
{
    // Verify optional companion data is borrowed or stored
    // without retaining unexpectedly large structures.
    kct_mcu_controller_boards board;
    kct_esp_microcontrollers_snapshot reconstructed;
    kct_esp_microcontrollers_device_snapshot companion_storage;

    mock_probe_attempts = 0;
    assert(kct_esp_microcontrollers_register_companion_probe(companion_probe)
        == ESP_OK);
    assert(kct_esp_microcontrollers_set_companion_probe_ready(true) == ESP_OK);

    // Without optional storage, the last search status is retained but not the
    // companion's full record. The record count describes stored information.
    assert(kct_mcu_controller_boards_initialize(&board) == ESP_OK);
    assert(board.companion_storage == NULL);
    assert(kct_mcu_controller_boards_get_microcontroller_snapshot(&board,
        &reconstructed) == ESP_OK);
    assert(reconstructed.companion_search_status ==
        KCT_ESP_MICROCONTROLLERS_COMPANION_SEARCH_FOUND);
    assert(reconstructed.detected_microcontroller_count == 1u);
    assert(!reconstructed.companion_microcontroller.detected);

    assert(kct_mcu_controller_boards_initialize_with_companion_storage(
               &board, &companion_storage) == ESP_OK);
    assert(board.companion_storage == &companion_storage);
    assert(companion_storage.detected);
    assert(kct_mcu_controller_boards_get_microcontroller_snapshot(&board,
        &reconstructed) == ESP_OK);
    assert(reconstructed.detected_microcontroller_count == 2u);
    assert(reconstructed.companion_microcontroller.chip_model == CHIP_ESP32C6);
    assert(reconstructed.has_single_core_microcontroller);
    assert(mock_probe_attempts == 2);
    assert(kct_mcu_controller_boards_get_configuration(&board) ==
        board.profile);
    assert(kct_mcu_controller_boards_deinitialize(&board) == ESP_OK);
    assert(!board.initialized);
    assert(board.profile == NULL);
    assert(kct_mcu_controller_boards_get_configuration(&board) == NULL);
    assert(companion_storage.detected);
    assert(kct_mcu_controller_boards_deinitialize(NULL) == ESP_ERR_INVALID_ARG);

    assert(kct_esp_microcontrollers_unregister_companion_probe() == ESP_OK);
}

/// @brief Validate low-overhead memory checkpoints and signed before/after
/// changes.
/// @details The test demonstrates that absent PSRAM is represented as zero and
/// that narrowing the output buffer cannot silently truncate diagnostics.
/// @details Capture memory snapshots and compare deltas without confusing
/// totals and free bytes.
static void test_memory_checkpoints(void)
{
    // Compare snapshot values before and after activity;
    // measurement failures must be reported, not hidden.
    kct_esp_microcontrollers_memory_checkpoint before;
    kct_esp_microcontrollers_memory_checkpoint after;
    char description[256];
    char too_short[12];

    assert(kct_esp_microcontrollers_capture_memory_checkpoint(NULL) ==
        ESP_ERR_INVALID_ARG);
    assert(kct_esp_microcontrollers_capture_memory_checkpoint(&before) ==
        ESP_OK);
    assert(before.internal_total_bytes == 512000u);
    assert(before.internal_free_bytes == 256000u);
    assert(before.internal_minimum_free_bytes == 128000u);
    assert(before.internal_largest_block_bytes == 128000u);
    assert(before.dma_free_bytes == 128000u);
    assert(before.psram_total_bytes == 8388608u);
    assert(kct_esp_microcontrollers_format_memory_checkpoint(
               &before, description, sizeof(description)) == ESP_OK);
    assert(strstr(description, "DMA free/min/largest") != NULL);
    assert(kct_esp_microcontrollers_format_memory_checkpoint(
               &before, too_short, sizeof(too_short)) == ESP_ERR_INVALID_SIZE);
    assert(kct_esp_microcontrollers_format_memory_checkpoint(
               NULL, description, sizeof(description)) == ESP_ERR_INVALID_ARG);

    mock_internal_free -= 4096u;
    mock_dma_free -= 1024u;
    mock_usable_psram = 0u;

    assert(kct_esp_microcontrollers_capture_memory_checkpoint(&after) ==
        ESP_OK);
    assert(after.psram_total_bytes == 0u);
    assert(after.psram_free_bytes == 0u);
    assert(kct_esp_microcontrollers_format_memory_change(
               &before, &after, description, sizeof(description)) == ESP_OK);
    assert(strstr(description, "internal -4096 B") != NULL);
    assert(strstr(description, "DMA -1024 B") != NULL);
    assert(strstr(description, "PSRAM -4194304 B") != NULL);
    assert(kct_esp_microcontrollers_format_memory_change(
               &before, &after, too_short, sizeof(too_short)) ==
                   ESP_ERR_INVALID_SIZE);
    assert(kct_esp_microcontrollers_format_memory_change(
               NULL, &after, description, sizeof(description)) ==
                   ESP_ERR_INVALID_ARG);

    // Exercise both signs and the complete 32-bit size_t range. Subtracting
    // uint32_t values before promotion would incorrectly wrap on ESP32.
    before.internal_free_bytes = UINT32_MAX;
    after.internal_free_bytes = 0u;
    before.dma_free_bytes = 0u;
    after.dma_free_bytes = UINT32_MAX;
    before.dma_largest_block_bytes = 1000u;
    after.dma_largest_block_bytes = 900u;
    before.psram_free_bytes = 900u;
    after.psram_free_bytes = 1000u;

    assert(kct_esp_microcontrollers_format_memory_change(
               &before, &after, description, sizeof(description)) == ESP_OK);
    assert(strstr(description, "internal -4294967295 B") != NULL);
    assert(strstr(description, "DMA 4294967295 B") != NULL);
    assert(strstr(description, "largest DMA block -100 B") != NULL);
    assert(strstr(description, "PSRAM 100 B") != NULL);

    // An unchanged checkpoint must report zero for every memory class.
    assert(kct_esp_microcontrollers_format_memory_change(
               &before, &before, description, sizeof(description)) == ESP_OK);
    assert(strstr(description, "internal 0 B") != NULL);
    assert(strstr(description, "DMA 0 B") != NULL);
    assert(strstr(description, "largest DMA block 0 B") != NULL);
    assert(strstr(description, "PSRAM 0 B") != NULL);

    mock_internal_free = 256000u;
    mock_dma_free = 128000u;
    mock_usable_psram = 8388608u;
}

/// @details Reset synthetic chip and memory state before separate discovery
/// scenarios.
int main(void)
{
    test_primary_capabilities_and_memory();
    test_board_optional_companion_storage();
    test_memory_checkpoints();
    test_companion_lifecycle();
    test_board_verification();
    return 0;
}

// End of file.
