///
/// @file kct_esp_microcontrollers.c
///
/// @brief Implements chip detection, capability snapshots, and companion
/// probing.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <string.h>
#include <inttypes.h>
#include <stdio.h>

#include "freertos/FreeRTOS.h"

#include "driver/gpio.h"
#include "esp_flash.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"

#include "kct_esp_microcontrollers.h"

static const char *kct_esp_microcontrollers_log_tag =
    "kct_esp_microcontrollers";
static kct_esp_microcontrollers_companion_probe_function
    kct_esp_microcontrollers_registered_companion_probe;
static portMUX_TYPE kct_esp_microcontrollers_companion_probe_lock =
    portMUX_INITIALIZER_UNLOCKED;
static bool kct_esp_microcontrollers_companion_probe_is_ready;

/// @brief Returns the framework capability flags known for a specific ESP-IDF
/// chip model.
/// @param chip_model ESP-IDF chip identifier whose known radio capabilities are
/// returned.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
static uint32_t
    kct_esp_microcontrollers_get_features_for_model(esp_chip_model_t chip_model)
{
    switch (chip_model) {
        case CHIP_ESP32:
            return KCT_ESP_MICROCONTROLLERS_FEATURE_WIFI |
                   KCT_ESP_MICROCONTROLLERS_FEATURE_BLUETOOTH_LOW_ENERGY |
                   KCT_ESP_MICROCONTROLLERS_FEATURE_BLUETOOTH_CLASSIC;
        case CHIP_ESP32S2:
            return KCT_ESP_MICROCONTROLLERS_FEATURE_WIFI;
        case CHIP_ESP32S3:
        case CHIP_ESP32C2:
        case CHIP_ESP32C3:
        case CHIP_ESP32C5:
        case CHIP_ESP32C61:
            return KCT_ESP_MICROCONTROLLERS_FEATURE_WIFI |
                   KCT_ESP_MICROCONTROLLERS_FEATURE_BLUETOOTH_LOW_ENERGY;
        case CHIP_ESP32C6:
            return KCT_ESP_MICROCONTROLLERS_FEATURE_WIFI |
                   KCT_ESP_MICROCONTROLLERS_FEATURE_BLUETOOTH_LOW_ENERGY |
                   KCT_ESP_MICROCONTROLLERS_FEATURE_IEEE_802154;
        case CHIP_ESP32H2:
            return KCT_ESP_MICROCONTROLLERS_FEATURE_BLUETOOTH_LOW_ENERGY |
                   KCT_ESP_MICROCONTROLLERS_FEATURE_IEEE_802154;
        case CHIP_ESP32P4:
        case CHIP_ESP32H21:
        case CHIP_ESP32H4:
        case CHIP_ESP32S31:
        case CHIP_POSIX_LINUX:
        default:
            return 0u;
    }
}

/// @brief Convert ESP-IDF chip capabilities to the stable KCT feature mask.
/// @details The ESP-IDF feature bits describe silicon support, not driver
/// readiness.
static uint32_t kct_esp_microcontrollers_get_features_from_chip_info(uint32_t
    features)
{
    uint32_t result = 0u;

    if((features & CHIP_FEATURE_WIFI_BGN) != 0u) {
        result |= KCT_ESP_MICROCONTROLLERS_FEATURE_WIFI;
    }

    if((features & CHIP_FEATURE_BLE) != 0u) {
        result |= KCT_ESP_MICROCONTROLLERS_FEATURE_BLUETOOTH_LOW_ENERGY;
    }

    if((features & CHIP_FEATURE_BT) != 0u) {
        result |= KCT_ESP_MICROCONTROLLERS_FEATURE_BLUETOOTH_CLASSIC;
    }

    if((features & CHIP_FEATURE_IEEE802154) != 0u) {
        result |= KCT_ESP_MICROCONTROLLERS_FEATURE_IEEE_802154;
    }

    return result;
}

/// @brief Sample the actual allocator and flash sizes without guessing from
/// module labels.
static void kct_esp_microcontrollers_measure_memory(
    kct_esp_microcontrollers_memory_information *memory,
    bool include_flash)
{
    if(include_flash) {
        memset(memory, 0, sizeof(*memory));

        uint32_t flash_size = 0u;
        if(esp_flash_get_physical_size(NULL, &flash_size) == ESP_OK) {
            memory->physical_flash_bytes = flash_size;
            memory->physical_flash_size_valid = true;
        }

        if(esp_flash_get_size(NULL, &flash_size) == ESP_OK) {
            memory->configured_flash_bytes = flash_size;
            memory->configured_flash_size_valid = true;
        }
    }

    memory->internal_total_bytes = heap_caps_get_total_size(MALLOC_CAP_INTERNAL
        | MALLOC_CAP_8BIT);
    memory->internal_free_bytes = heap_caps_get_free_size(MALLOC_CAP_INTERNAL |
        MALLOC_CAP_8BIT);
    memory->internal_largest_block_bytes =
        heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);

    memory->dma_total_bytes = heap_caps_get_total_size(MALLOC_CAP_INTERNAL |
        MALLOC_CAP_DMA);
    memory->dma_free_bytes = heap_caps_get_free_size(MALLOC_CAP_INTERNAL |
        MALLOC_CAP_DMA);
    memory->dma_largest_block_bytes =
        heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);

    memory->psram_accessible_bytes = heap_caps_get_total_size(MALLOC_CAP_SPIRAM
        | MALLOC_CAP_8BIT);
    memory->psram_free_bytes = heap_caps_get_free_size(MALLOC_CAP_SPIRAM |
        MALLOC_CAP_8BIT);
    memory->psram_largest_block_bytes =
        heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
}

/// @brief Logs the framework warning when a detected chip has fewer than two
/// cores.
/// @param microcontroller_device_snapshot Per-device snapshot populated or
/// inspected by the operation.
/// @param microcontroller_role_name Log label distinguishing the primary chip
/// from its companion.
static void kct_esp_microcontrollers_log_core_count(
    const kct_esp_microcontrollers_device_snapshot
        *microcontroller_device_snapshot,
    const char *microcontroller_role_name)
{
    if(microcontroller_device_snapshot->processor_core_count < 2u) {
        ESP_LOGW(
            kct_esp_microcontrollers_log_tag,
            "%s microcontroller %s has %" PRIu8 " processor core; "
            "this framework is designed for dual-core or greater devices",
            microcontroller_role_name,
            kct_esp_microcontrollers_get_model_name(
                microcontroller_device_snapshot->chip_model),
            microcontroller_device_snapshot->processor_core_count);
    }
}

/// @brief Copies chip identity and runtime heap measurements into the primary
/// device snapshot.
/// @param microcontroller_device_snapshot Per-device snapshot populated or
/// inspected by the operation.
/// @param chip_information ESP-IDF chip information returned for the primary
/// processor.
static void kct_esp_microcontrollers_copy_primary_information(
    kct_esp_microcontrollers_device_snapshot *microcontroller_device_snapshot,
    const esp_chip_info_t *chip_information)
{
    microcontroller_device_snapshot->detected = true;
    microcontroller_device_snapshot->chip_model = chip_information->model;
    microcontroller_device_snapshot->chip_revision = chip_information->revision;
    microcontroller_device_snapshot->processor_core_count =
        chip_information->cores;
    microcontroller_device_snapshot->available_feature_flags =
        kct_esp_microcontrollers_get_features_from_chip_info(
            chip_information->features);
    microcontroller_device_snapshot->feature_source =
        KCT_ESP_MICROCONTROLLERS_FEATURE_SOURCE_ESP_IDF;
    microcontroller_device_snapshot->enabled_feature_flags = 0u;
    microcontroller_device_snapshot->free_heap_bytes = esp_get_free_heap_size();
    microcontroller_device_snapshot->minimum_free_heap_bytes =
        esp_get_minimum_free_heap_size();
    kct_esp_microcontrollers_measure_memory(
        &microcontroller_device_snapshot->memory, true);
    microcontroller_device_snapshot->valid_information_flags =
        KCT_ESP_MICROCONTROLLERS_INFORMATION_CHIP_MODEL |
        KCT_ESP_MICROCONTROLLERS_INFORMATION_CHIP_REVISION |
        KCT_ESP_MICROCONTROLLERS_INFORMATION_PROCESSOR_CORE_COUNT |
        KCT_ESP_MICROCONTROLLERS_INFORMATION_AVAILABLE_FEATURE_FLAGS |
        KCT_ESP_MICROCONTROLLERS_INFORMATION_FREE_HEAP_BYTES |
        KCT_ESP_MICROCONTROLLERS_INFORMATION_MINIMUM_FREE_HEAP_BYTES |
        KCT_ESP_MICROCONTROLLERS_INFORMATION_MEMORY;
}

/// @brief Invokes the registered board-specific probe and validates its
/// companion-device record.
/// @param microcontroller_snapshot Snapshot populated with detected processor
/// information.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
static esp_err_t kct_esp_microcontrollers_run_companion_probe(
    kct_esp_microcontrollers_snapshot *microcontroller_snapshot)
{

    microcontroller_snapshot->companion_detection_attempted = false;
    kct_esp_microcontrollers_device_snapshot
        *companion_microcontroller_snapshot =
        &microcontroller_snapshot->companion_microcontroller;
    memset(companion_microcontroller_snapshot, 0,
        sizeof(*companion_microcontroller_snapshot));
    microcontroller_snapshot->detected_microcontroller_count = 1u;
    microcontroller_snapshot->has_single_core_microcontroller =
        microcontroller_snapshot->primary_microcontroller.processor_core_count
            < 2u;
    portENTER_CRITICAL(&kct_esp_microcontrollers_companion_probe_lock);
    kct_esp_microcontrollers_companion_probe_function companion_probe_function =
        kct_esp_microcontrollers_registered_companion_probe;
    bool probe_ready = kct_esp_microcontrollers_companion_probe_is_ready;
    portEXIT_CRITICAL(&kct_esp_microcontrollers_companion_probe_lock);
    microcontroller_snapshot->companion_probe_ready = probe_ready;

    if(companion_probe_function == NULL) {
        microcontroller_snapshot->companion_search_status =
            KCT_ESP_MICROCONTROLLERS_COMPANION_SEARCH_NOT_CONFIGURED;
        microcontroller_snapshot->companion_detection_error =
            ESP_ERR_NOT_SUPPORTED;
        ESP_LOGW(
            kct_esp_microcontrollers_log_tag,
            "Companion discovery requested but no typed probe is registered");
        return ESP_ERR_NOT_SUPPORTED;
    }

    if(!probe_ready) {
        microcontroller_snapshot->companion_search_status =
            KCT_ESP_MICROCONTROLLERS_COMPANION_SEARCH_NOT_READY;
        microcontroller_snapshot->companion_detection_error =
            ESP_ERR_INVALID_STATE;
        return ESP_ERR_INVALID_STATE;
    }

    microcontroller_snapshot->companion_detection_attempted = true;
    esp_err_t probe_result =
        companion_probe_function(companion_microcontroller_snapshot);
    if(probe_result == ESP_ERR_NOT_FOUND) {
        microcontroller_snapshot->companion_search_status =
            KCT_ESP_MICROCONTROLLERS_COMPANION_SEARCH_NOT_FOUND;
        microcontroller_snapshot->companion_detection_error = probe_result;
        ESP_LOGW(
            kct_esp_microcontrollers_log_tag,
            "Companion probe completed, but no second microcontroller "
            "was found");
        return probe_result;
    }

    if(probe_result != ESP_OK) {
        microcontroller_snapshot->companion_search_status =
            KCT_ESP_MICROCONTROLLERS_COMPANION_SEARCH_FAILED;
        microcontroller_snapshot->companion_detection_error = probe_result;
        ESP_LOGW(
            kct_esp_microcontrollers_log_tag,
            "Companion probe failed: %s",
            esp_err_to_name(probe_result));
        return probe_result;
    }

    uint32_t required_information_flags =
        KCT_ESP_MICROCONTROLLERS_INFORMATION_CHIP_MODEL |
        KCT_ESP_MICROCONTROLLERS_INFORMATION_PROCESSOR_CORE_COUNT;
    if((companion_microcontroller_snapshot->valid_information_flags &
         required_information_flags) != required_information_flags ||
        companion_microcontroller_snapshot->processor_core_count == 0u) {
        microcontroller_snapshot->companion_search_status =
            KCT_ESP_MICROCONTROLLERS_COMPANION_SEARCH_FAILED;
        microcontroller_snapshot->companion_detection_error =
            ESP_ERR_INVALID_RESPONSE;
        memset(companion_microcontroller_snapshot, 0,
            sizeof(*companion_microcontroller_snapshot));
        ESP_LOGW(
            kct_esp_microcontrollers_log_tag,
            "Companion probe returned incomplete identification data; "
            "chip model and core count are required");
        return ESP_ERR_INVALID_RESPONSE;
    }

    companion_microcontroller_snapshot->detected = true;
    companion_microcontroller_snapshot->feature_source =
        KCT_ESP_MICROCONTROLLERS_FEATURE_SOURCE_COMPANION_REPORT;
    if((companion_microcontroller_snapshot->valid_information_flags &
         KCT_ESP_MICROCONTROLLERS_INFORMATION_AVAILABLE_FEATURE_FLAGS) == 0u) {
        companion_microcontroller_snapshot->available_feature_flags =
            kct_esp_microcontrollers_get_features_for_model(
                companion_microcontroller_snapshot->chip_model);
        companion_microcontroller_snapshot->valid_information_flags |=
            KCT_ESP_MICROCONTROLLERS_INFORMATION_AVAILABLE_FEATURE_FLAGS;
    }

    microcontroller_snapshot->detected_microcontroller_count = 2u;
    microcontroller_snapshot->companion_search_status =
        KCT_ESP_MICROCONTROLLERS_COMPANION_SEARCH_FOUND;
    microcontroller_snapshot->companion_detection_error = ESP_OK;

    if(companion_microcontroller_snapshot->processor_core_count < 2u) {
        microcontroller_snapshot->has_single_core_microcontroller = true;
    }

    kct_esp_microcontrollers_log_core_count(companion_microcontroller_snapshot,
        "Companion");

    ESP_LOGI(
        kct_esp_microcontrollers_log_tag,
        "Detected companion microcontroller: %s, %" PRIu8 " core(s)",
        kct_esp_microcontrollers_get_model_name(
            companion_microcontroller_snapshot->chip_model),
        companion_microcontroller_snapshot->processor_core_count);

    return ESP_OK;
}

/// @brief Registers the typed callback used to discover an ESP32-P4 companion
/// processor.
/// @param companion_probe_function Typed callback that queries the
/// board-specific companion transport.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
esp_err_t kct_esp_microcontrollers_register_companion_probe(
    kct_esp_microcontrollers_companion_probe_function companion_probe_function)
{
    if(companion_probe_function == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    portENTER_CRITICAL(&kct_esp_microcontrollers_companion_probe_lock);
    kct_esp_microcontrollers_registered_companion_probe =
        companion_probe_function;
    kct_esp_microcontrollers_companion_probe_is_ready = false;
    portEXIT_CRITICAL(&kct_esp_microcontrollers_companion_probe_lock);

    return ESP_OK;
}

/// @brief Removes the registered companion callback so new detections do not
/// invoke it.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
esp_err_t kct_esp_microcontrollers_unregister_companion_probe(void)
{
    portENTER_CRITICAL(&kct_esp_microcontrollers_companion_probe_lock);
    kct_esp_microcontrollers_registered_companion_probe = NULL;
    kct_esp_microcontrollers_companion_probe_is_ready = false;
    portEXIT_CRITICAL(&kct_esp_microcontrollers_companion_probe_lock);

    return ESP_OK;
}

/// @brief Detects the primary processor and automatically attempts companion
/// discovery for ESP32-P4.
/// @param microcontroller_snapshot Snapshot populated with detected processor
/// information.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
esp_err_t kct_esp_microcontrollers_detect(kct_esp_microcontrollers_snapshot
    *microcontroller_snapshot)
{
    if(microcontroller_snapshot == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    memset(microcontroller_snapshot, 0, sizeof(*microcontroller_snapshot));
    esp_chip_info_t chip_information;
    esp_chip_info(&chip_information);
    kct_esp_microcontrollers_copy_primary_information(
        &microcontroller_snapshot->primary_microcontroller,
        &chip_information);
    microcontroller_snapshot->detected_microcontroller_count = 1u;
    microcontroller_snapshot->companion_search_status =
        KCT_ESP_MICROCONTROLLERS_COMPANION_SEARCH_NOT_REQUIRED;
    microcontroller_snapshot->companion_detection_error = ESP_OK;
    microcontroller_snapshot->has_single_core_microcontroller =
        chip_information.cores < 2u;

    ESP_LOGI(
        kct_esp_microcontrollers_log_tag,
        "Detected primary microcontroller: %s, %" PRIu8 " core(s)",
        kct_esp_microcontrollers_get_model_name(chip_information.model),
        chip_information.cores);

    kct_esp_microcontrollers_log_core_count(
        &microcontroller_snapshot->primary_microcontroller,
        "Primary");

    microcontroller_snapshot->companion_detection_required =
        chip_information.model == CHIP_ESP32P4;

    // Never contact an unregistered transport. ESP32-P4 reports that a
    // companion may be required even when none has been configured.
    portENTER_CRITICAL(&kct_esp_microcontrollers_companion_probe_lock);
    bool has_companion_probe =
        kct_esp_microcontrollers_registered_companion_probe != NULL;
    portEXIT_CRITICAL(&kct_esp_microcontrollers_companion_probe_lock);

    if(has_companion_probe ||
        microcontroller_snapshot->companion_detection_required) {
        kct_esp_microcontrollers_run_companion_probe(microcontroller_snapshot);
    }

    return ESP_OK;
}

/// @brief Retries ESP32-P4 companion discovery after the transport has become
/// available.
/// @param microcontroller_snapshot Snapshot populated with detected processor
/// information.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
esp_err_t kct_esp_microcontrollers_search_for_companion(
    kct_esp_microcontrollers_snapshot *microcontroller_snapshot)
{
    if(microcontroller_snapshot == NULL ||
        !microcontroller_snapshot->primary_microcontroller.detected) {
        return ESP_ERR_INVALID_ARG;
    }

    return
        kct_esp_microcontrollers_run_companion_probe(microcontroller_snapshot);
}

/// @brief Set readiness for the registered, typed companion probe.
esp_err_t kct_esp_microcontrollers_set_companion_probe_ready(bool ready)
{
    portENTER_CRITICAL(&kct_esp_microcontrollers_companion_probe_lock);
    bool registered = kct_esp_microcontrollers_registered_companion_probe !=
        NULL;
    if(registered) {
        kct_esp_microcontrollers_companion_probe_is_ready = ready;
    }
    portEXIT_CRITICAL(&kct_esp_microcontrollers_companion_probe_lock);

    return registered ? ESP_OK : ESP_ERR_INVALID_STATE;
}

/// @brief Return the primary device's actual accessible memory information.
esp_err_t kct_esp_microcontrollers_get_memory_information(
    const kct_esp_microcontrollers_snapshot *snapshot,
    kct_esp_microcontrollers_memory_information *information)
{
    if(snapshot == NULL || information == NULL ||
        !snapshot->primary_microcontroller.detected) {
        return ESP_ERR_INVALID_ARG;
    }

    *information = snapshot->primary_microcontroller.memory;

    return ESP_OK;
}

/// @brief Refresh live heap metrics without discarding identity or application
/// intent.
esp_err_t kct_esp_microcontrollers_refresh_runtime_information(
    kct_esp_microcontrollers_snapshot *snapshot)
{
    if(snapshot == NULL || !snapshot->primary_microcontroller.detected) {
        return ESP_ERR_INVALID_ARG;
    }

    kct_esp_microcontrollers_device_snapshot *primary =
        &snapshot->primary_microcontroller;
    primary->free_heap_bytes = esp_get_free_heap_size();
    primary->minimum_free_heap_bytes = esp_get_minimum_free_heap_size();
    kct_esp_microcontrollers_measure_memory(&primary->memory, false);
    primary->valid_information_flags |=
        KCT_ESP_MICROCONTROLLERS_INFORMATION_FREE_HEAP_BYTES |
        KCT_ESP_MICROCONTROLLERS_INFORMATION_MINIMUM_FREE_HEAP_BYTES |
        KCT_ESP_MICROCONTROLLERS_INFORMATION_MEMORY;

    return ESP_OK;
}

/// @brief Return the known support and manually recorded intent for one
/// feature.
kct_esp_microcontrollers_capability_status
    kct_esp_microcontrollers_get_capability_status(
    const kct_esp_microcontrollers_device_snapshot *device,
    kct_esp_microcontrollers_feature feature)
{
    uint32_t bit = feature;
    uint32_t known = KCT_ESP_MICROCONTROLLERS_FEATURE_WIFI |
        KCT_ESP_MICROCONTROLLERS_FEATURE_BLUETOOTH_LOW_ENERGY |
        KCT_ESP_MICROCONTROLLERS_FEATURE_BLUETOOTH_CLASSIC |
        KCT_ESP_MICROCONTROLLERS_FEATURE_IEEE_802154;

    if(device == NULL || !device->detected || bit == 0u || (bit & (bit - 1u))
        != 0u ||
        (bit & known) == 0u ||
        (device->valid_information_flags &
         KCT_ESP_MICROCONTROLLERS_INFORMATION_AVAILABLE_FEATURE_FLAGS) == 0u) {
        return KCT_ESP_MICROCONTROLLERS_CAPABILITY_UNKNOWN;
    }

    if((device->available_feature_flags & bit) == 0u) {
        return KCT_ESP_MICROCONTROLLERS_CAPABILITY_UNAVAILABLE;
    }

    return (device->enabled_feature_flags & bit) != 0u ?
        KCT_ESP_MICROCONTROLLERS_CAPABILITY_RECORDED_ENABLED :
        KCT_ESP_MICROCONTROLLERS_CAPABILITY_AVAILABLE;
}

/// @brief Query the ESP-IDF target's actual input and output GPIO restrictions.
bool kct_esp_microcontrollers_gpio_is_usable(gpio_num_t gpio,
    bool output_required)
{
    if(gpio < 0 || gpio >= GPIO_NUM_MAX) {
        return false;
    }

    return output_required ? GPIO_IS_VALID_OUTPUT_GPIO(gpio) :
        GPIO_IS_VALID_GPIO(gpio);
}

/// @brief Render a short non-identifying summary into a caller-owned buffer.
esp_err_t kct_esp_microcontrollers_format_diagnostic(
    const kct_esp_microcontrollers_snapshot *snapshot,
    char *buffer,
    size_t capacity)
{
    if(snapshot == NULL || buffer == NULL || capacity == 0u ||
        !snapshot->primary_microcontroller.detected) {
        return ESP_ERR_INVALID_ARG;
    }

    const kct_esp_microcontrollers_device_snapshot *primary =
        &snapshot->primary_microcontroller;
    int length = snprintf(buffer, capacity,
        "Chip: %s, revision %u, %u core(s); features: 0x%08" PRIx32 "; "
        "flash: %" PRIu32 " bytes (%s); accessible PSRAM: %zu bytes; "
        "free internal RAM: %zu bytes; companion: %s",
        kct_esp_microcontrollers_get_model_name(primary->chip_model),
        primary->chip_revision,
        primary->processor_core_count,
        primary->available_feature_flags,
        primary->memory.physical_flash_bytes,
        primary->memory.physical_flash_size_valid ? "measured" : "unknown",
        primary->memory.psram_accessible_bytes,
        primary->memory.internal_free_bytes,
        kct_esp_microcontrollers_get_companion_search_status_name(
            snapshot->companion_search_status));

    if(length < 0) {
        return ESP_ERR_INVALID_SIZE;
    }

    const size_t written_length = length;

    return written_length >= capacity ? ESP_ERR_INVALID_SIZE : ESP_OK;
}

/// @brief Checks that a detected device supports every requested feature flag.
/// @param microcontroller_device_snapshot Per-device snapshot populated or
/// inspected by the operation.
/// @param required_feature_flags Combined capability mask required from the
/// selected processor.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
esp_err_t kct_esp_microcontrollers_validate_required_features(
    const kct_esp_microcontrollers_device_snapshot
        *microcontroller_device_snapshot,
    uint32_t required_feature_flags)
{
    if(microcontroller_device_snapshot == NULL ||
        !microcontroller_device_snapshot->detected) {
        return ESP_ERR_INVALID_ARG;
    }

    if((microcontroller_device_snapshot->valid_information_flags &
         KCT_ESP_MICROCONTROLLERS_INFORMATION_AVAILABLE_FEATURE_FLAGS) == 0u) {
        return ESP_ERR_INVALID_STATE;
    }

    if((microcontroller_device_snapshot->available_feature_flags &
        required_feature_flags) !=
        required_feature_flags) {
        return ESP_ERR_NOT_SUPPORTED;
    }

    return ESP_OK;
}

/// @brief Marks one available capability as enabled in the device snapshot.
/// @param microcontroller_device_snapshot Per-device snapshot populated or
/// inspected by the operation.
/// @param feature Single feature flag to query or update.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
esp_err_t kct_esp_microcontrollers_enable_feature(
    kct_esp_microcontrollers_device_snapshot *microcontroller_device_snapshot,
    kct_esp_microcontrollers_feature feature)
{
    if(microcontroller_device_snapshot == NULL ||
        !microcontroller_device_snapshot->detected ||
        feature == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t validation_result =
        kct_esp_microcontrollers_validate_required_features(
        microcontroller_device_snapshot,
        feature);
    if(validation_result != ESP_OK) {
        return validation_result;
    }

    microcontroller_device_snapshot->enabled_feature_flags |= feature;

    return ESP_OK;
}

/// @brief Clears one capability from the device snapshot enabled-feature flags.
/// @param microcontroller_device_snapshot Per-device snapshot populated or
/// inspected by the operation.
/// @param feature Single feature flag to query or update.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
esp_err_t kct_esp_microcontrollers_disable_feature(
    kct_esp_microcontrollers_device_snapshot *microcontroller_device_snapshot,
    kct_esp_microcontrollers_feature feature)
{
    if(microcontroller_device_snapshot == NULL ||
        !microcontroller_device_snapshot->detected ||
        feature == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    microcontroller_device_snapshot->enabled_feature_flags &= ~(feature);
    return ESP_OK;
}

/// @brief Checks whether a capability is listed as available for a detected
/// chip.
/// @param microcontroller_device_snapshot Per-device snapshot populated or
/// inspected by the operation.
/// @param feature Single feature flag to query or update.
/// @return true or false according to the documented predicate.
bool kct_esp_microcontrollers_feature_is_available(
    const kct_esp_microcontrollers_device_snapshot
        *microcontroller_device_snapshot,
    kct_esp_microcontrollers_feature feature)
{
    if(microcontroller_device_snapshot == NULL ||
        !microcontroller_device_snapshot->detected ||
        feature == 0) {
        return false;
    }

    return (microcontroller_device_snapshot->available_feature_flags & feature)
        == feature;
}

/// @brief Returns a stable name for a companion-search result.
/// @param companion_search_status Search state to convert into a stable
/// descriptive string.
/// @return A read-only pointer to the requested value, or NULL when
/// unavailable.
const char *kct_esp_microcontrollers_get_companion_search_status_name(
    kct_esp_microcontrollers_companion_search_status companion_search_status)
{
    switch (companion_search_status) {
        case KCT_ESP_MICROCONTROLLERS_COMPANION_SEARCH_NOT_REQUIRED:
            return "not required";
        case KCT_ESP_MICROCONTROLLERS_COMPANION_SEARCH_NOT_CONFIGURED:
            return "probe not configured";
        case KCT_ESP_MICROCONTROLLERS_COMPANION_SEARCH_FOUND:
            return "companion found";
        case KCT_ESP_MICROCONTROLLERS_COMPANION_SEARCH_NOT_FOUND:
            return "companion not found";
        case KCT_ESP_MICROCONTROLLERS_COMPANION_SEARCH_FAILED:
            return "probe failed";
        case KCT_ESP_MICROCONTROLLERS_COMPANION_SEARCH_NOT_READY:
            return "transport not ready";
        default:
            return "unknown status";
    }
}

/// @brief Returns a stable name for an ESP-IDF chip model.
/// @param chip_model ESP-IDF chip identifier whose known radio capabilities are
/// returned.
/// @return A read-only pointer to the requested value, or NULL when
/// unavailable.
const char *kct_esp_microcontrollers_get_model_name(esp_chip_model_t chip_model)
{
    switch (chip_model) {
        case CHIP_ESP32:
            return "ESP32";
        case CHIP_ESP32S2:
            return "ESP32-S2";
        case CHIP_ESP32S3:
            return "ESP32-S3";
        case CHIP_ESP32C2:
            return "ESP32-C2";
        case CHIP_ESP32C3:
            return "ESP32-C3";
        case CHIP_ESP32C5:
            return "ESP32-C5";
        case CHIP_ESP32C6:
            return "ESP32-C6";
        case CHIP_ESP32C61:
            return "ESP32-C61";
        case CHIP_ESP32H2:
            return "ESP32-H2";
        case CHIP_ESP32P4:
            return "ESP32-P4";
        case CHIP_ESP32H21:
            return "ESP32-H21";
        case CHIP_ESP32H4:
            return "ESP32-H4";
        case CHIP_ESP32S31:
            return "ESP32-S31";
        case CHIP_POSIX_LINUX:
            return "POSIX/Linux simulator";
        default:
            return "Unknown ESP32-family microcontroller";
    }
}

// End of file.
