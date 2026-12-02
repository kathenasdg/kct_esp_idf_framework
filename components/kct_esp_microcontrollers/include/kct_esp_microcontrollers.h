///
/// @file kct_esp_microcontrollers.h
///
/// @brief Public microcontroller detection, capability, and companion-probe
/// APIs.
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
#include "esp_chip_info.h"
#include "esp_err.h"

enum {
    KCT_ESP_MICROCONTROLLERS_DETECTED_DEVICE_LIMIT = 2
};

/// @brief Enumerates hardware capabilities that can be reported for a
/// microcontroller.
typedef enum {
    /// @brief Represents microcontroller feature wifi.
    KCT_ESP_MICROCONTROLLERS_FEATURE_WIFI = 1u << 0,
    /// @brief Represents microcontroller feature bluetooth low energy.
    KCT_ESP_MICROCONTROLLERS_FEATURE_BLUETOOTH_LOW_ENERGY = 1u << 1,
    /// @brief Represents microcontroller feature bluetooth classic.
    KCT_ESP_MICROCONTROLLERS_FEATURE_BLUETOOTH_CLASSIC = 1u << 2,
    KCT_ESP_MICROCONTROLLERS_FEATURE_IEEE_802154 = 1u << 3
} kct_esp_microcontrollers_feature;

/// @brief Defines validity bits for the fields stored in a device snapshot.
typedef enum {
    /// @brief Represents microcontroller information chip model.
    KCT_ESP_MICROCONTROLLERS_INFORMATION_CHIP_MODEL = 1u << 0,
    /// @brief Represents microcontroller information chip revision.
    KCT_ESP_MICROCONTROLLERS_INFORMATION_CHIP_REVISION = 1u << 1,
    /// @brief Represents microcontroller information processor core count.
    KCT_ESP_MICROCONTROLLERS_INFORMATION_PROCESSOR_CORE_COUNT = 1u << 2,
    /// @brief Represents microcontroller information available feature flags.
    KCT_ESP_MICROCONTROLLERS_INFORMATION_AVAILABLE_FEATURE_FLAGS = 1u << 3,
    /// @brief Represents microcontroller information free heap bytes.
    KCT_ESP_MICROCONTROLLERS_INFORMATION_FREE_HEAP_BYTES = 1u << 4,
    KCT_ESP_MICROCONTROLLERS_INFORMATION_MINIMUM_FREE_HEAP_BYTES = 1u << 5,
    KCT_ESP_MICROCONTROLLERS_INFORMATION_MEMORY = 1u << 6
} kct_esp_microcontrollers_information_field;

/// @brief Reports whether ESP32-P4 companion discovery was required, attempted,
/// and successful.
typedef enum {
    /// @brief Represents microcontroller companion search not required.
    KCT_ESP_MICROCONTROLLERS_COMPANION_SEARCH_NOT_REQUIRED = 0,
    /// @brief Represents microcontroller companion search not configured.
    KCT_ESP_MICROCONTROLLERS_COMPANION_SEARCH_NOT_CONFIGURED,
    /// @brief Represents microcontroller companion search found.
    KCT_ESP_MICROCONTROLLERS_COMPANION_SEARCH_FOUND,
    /// @brief Represents microcontroller companion search not found.
    KCT_ESP_MICROCONTROLLERS_COMPANION_SEARCH_NOT_FOUND,
    KCT_ESP_MICROCONTROLLERS_COMPANION_SEARCH_FAILED,
    KCT_ESP_MICROCONTROLLERS_COMPANION_SEARCH_NOT_READY
} kct_esp_microcontrollers_companion_search_status;

/// @brief States where the reported feature information originated.
typedef enum {
    KCT_ESP_MICROCONTROLLERS_FEATURE_SOURCE_UNKNOWN = 0,
    KCT_ESP_MICROCONTROLLERS_FEATURE_SOURCE_ESP_IDF,
    KCT_ESP_MICROCONTROLLERS_FEATURE_SOURCE_COMPANION_REPORT,
    KCT_ESP_MICROCONTROLLERS_FEATURE_SOURCE_CHIP_MODEL_FALLBACK
} kct_esp_microcontrollers_feature_source;

/// @brief Distinguishes hardware support from an application-maintained flag.
/// @note RECORDED_ENABLED does not mean that a radio driver is initialised.
typedef enum {
    KCT_ESP_MICROCONTROLLERS_CAPABILITY_UNKNOWN = 0,
    KCT_ESP_MICROCONTROLLERS_CAPABILITY_UNAVAILABLE,
    KCT_ESP_MICROCONTROLLERS_CAPABILITY_AVAILABLE,
    KCT_ESP_MICROCONTROLLERS_CAPABILITY_RECORDED_ENABLED
} kct_esp_microcontrollers_capability_status;

/// @brief State of a local wireless driver during a read-only check.
/// @details A running radio need not be connected to another device.
typedef enum {
    KCT_ESP_MICROCONTROLLERS_WIRELESS_NOT_BUILT = 0,
    KCT_ESP_MICROCONTROLLERS_WIRELESS_NO_HARDWARE,
    KCT_ESP_MICROCONTROLLERS_WIRELESS_NOT_INITIALISED,
    KCT_ESP_MICROCONTROLLERS_WIRELESS_NOT_STARTED,
    KCT_ESP_MICROCONTROLLERS_WIRELESS_CONTROLLER_ENABLED,
    KCT_ESP_MICROCONTROLLERS_WIRELESS_CHECK_FAILED
} kct_esp_microcontrollers_wireless_status;

/// @brief Local radio capability and current controller state.
typedef struct {
    kct_esp_microcontrollers_wireless_status status;
    esp_err_t check_error; ///< Driver failure, or ESP_OK.
    bool included_in_build; ///< The selected driver was compiled in.
    bool chip_has_hardware; ///< The local chip provides this radio type.
} kct_esp_microcontrollers_wireless_information;

/// @brief Inspect built-in Wi-Fi without starting it or connecting.
esp_err_t kct_esp_microcontrollers_check_wifi(
    kct_esp_microcontrollers_wireless_information *information);

/// @brief Inspect Bluetooth Classic without starting the controller.
esp_err_t kct_esp_microcontrollers_check_bluetooth_classic(
    kct_esp_microcontrollers_wireless_information *information);

/// @brief Inspect Bluetooth Low Energy without starting the controller.
esp_err_t kct_esp_microcontrollers_check_bluetooth_ble(
    kct_esp_microcontrollers_wireless_information *information);

/// @brief Describe a radio-controller state in simple English.
const char *kct_esp_microcontrollers_get_wireless_status_name(
    kct_esp_microcontrollers_wireless_status status);

/// @brief Current ESP-NOW driver state, or why it cannot be used.
/// @details These values report live local driver readiness, not whether
/// another ESP-NOW device can be reached.
typedef enum {
    KCT_ESP_MICROCONTROLLERS_ESP_NOW_DISABLED = 0,
    KCT_ESP_MICROCONTROLLERS_ESP_NOW_NO_WIFI,
    KCT_ESP_MICROCONTROLLERS_ESP_NOW_WIFI_UNINITIALISED,
    KCT_ESP_MICROCONTROLLERS_ESP_NOW_WIFI_STOPPED,
    KCT_ESP_MICROCONTROLLERS_ESP_NOW_UNINITIALISED,
    KCT_ESP_MICROCONTROLLERS_ESP_NOW_ACTIVE,
    KCT_ESP_MICROCONTROLLERS_ESP_NOW_ERROR
} kct_esp_microcontrollers_esp_now_state;

/// @brief Compact, caller-owned snapshot of local ESP-NOW readiness.
/// @details A disabled result means that the selected firmware omits the
/// local ESP-NOW driver. No other capability flags need interpreting.
typedef struct {
    kct_esp_microcontrollers_esp_now_state state;
    esp_err_t error; ///< Driver error, or ESP_OK for a known state.
    int peer_count; ///< Registered peers, meaningful only when active.
} kct_esp_microcontrollers_esp_now_snapshot;

/// @brief Inspect local ESP-NOW without initialising or changing drivers.
/// @param snapshot Caller-owned output, cleared on each call.
/// @return ESP_OK for a known state; otherwise the driver error.
esp_err_t kct_esp_microcontrollers_inspect_esp_now(
    kct_esp_microcontrollers_esp_now_snapshot *snapshot);

/// @brief Describe an ESP-NOW state in plain British English.
const char *kct_esp_microcontrollers_describe_esp_now(
    kct_esp_microcontrollers_esp_now_state state);

/// @brief Captures usable memory resources rather than assuming memory from a
/// module name.
/// @details All totals refer to memory accessible to the running application.
/// Installed but
/// uninitialised PSRAM cannot be established from heap capabilities alone.
typedef struct {
    /// @brief Flash chip size actually reported by ESP-IDF, when available.
    uint32_t physical_flash_bytes;
    /// @brief Flash size used by firmware configuration, when available.
    uint32_t configured_flash_bytes;
    size_t internal_total_bytes; ///< Total internal eight-bit-capable heap.
    size_t internal_free_bytes; ///< Currently free internal heap.
    /// @brief Largest contiguous internal allocation.
    size_t internal_largest_block_bytes;
    size_t dma_total_bytes; ///< Total internal DMA-capable heap.
    size_t dma_free_bytes; ///< Currently free internal DMA-capable heap.
    /// @brief Largest contiguous internal DMA allocation.
    size_t dma_largest_block_bytes;
    /// @brief External memory available through the heap allocator.
    size_t psram_accessible_bytes;
    size_t psram_free_bytes; ///< Currently free external heap.
    /// @brief Largest contiguous external allocation.
    size_t psram_largest_block_bytes;
    bool physical_flash_size_valid; ///< True only if the flash probe succeeded.
    /// @brief True only if configured flash size could be read.
    bool configured_flash_size_valid;
} kct_esp_microcontrollers_memory_information;

/// @brief A caller-owned memory checkpoint requiring no heap allocation.
/// @details Capture one checkpoint before a hardware operation and another
/// afterwards to compare allocator pressure. Internal and DMA heaps overlap:
/// their values must not be added together. Minimum free values are ESP-IDF
/// lifetime low-water marks, not measurements confined to the checkpoint
/// interval.
/// @note An external-memory total of zero means no allocator-accessible PSRAM
/// was reported; it does not establish whether physical PSRAM is installed.
typedef struct {
    /// @brief Internal memory available to the eight-bit allocator.
    size_t internal_total_bytes;
    size_t internal_free_bytes; ///< Internal memory free at capture time.
    /// @brief Minimum free internal memory reported by ESP-IDF.
    size_t internal_minimum_free_bytes;
    /// @brief Largest available contiguous internal block.
    size_t internal_largest_block_bytes;

    /// @brief Total internal DMA-capable memory; overlaps internal_total_bytes.
    size_t dma_total_bytes;
    /// @brief Internal DMA-capable memory free at capture time.
    size_t dma_free_bytes;
    /// @brief Lowest free DMA-capable memory reported by ESP-IDF.
    size_t dma_minimum_free_bytes;
    size_t dma_largest_block_bytes; ///< Largest contiguous DMA-capable block.

    size_t psram_total_bytes; ///< Heap-accessible external memory, if any.
    /// @brief Heap-accessible external memory free at capture time.
    size_t psram_free_bytes;
    /// @brief Lowest available external memory reported by ESP-IDF.
    size_t psram_minimum_free_bytes;
    /// @brief Largest available contiguous external memory block.
    size_t psram_largest_block_bytes;
} kct_esp_microcontrollers_memory_checkpoint;

/// @brief Capture a lightweight snapshot of internal, DMA-capable and external
/// heaps.
/// @param checkpoint Caller-owned structure receiving current heap statistics.
/// @return ESP_OK on success, or ESP_ERR_INVALID_ARG for a missing output.
esp_err_t kct_esp_microcontrollers_capture_memory_checkpoint(
    kct_esp_microcontrollers_memory_checkpoint *checkpoint);

/// @brief Format memory use in a caller-supplied text buffer without
/// allocations.
/// @param checkpoint A previously captured memory checkpoint.
/// @param buffer Output buffer for a single-line human-readable report.
/// @param capacity Total number of bytes available in the output buffer.
/// @return ESP_OK on success; ESP_ERR_INVALID_SIZE when the buffer is too
/// short.
esp_err_t kct_esp_microcontrollers_format_memory_checkpoint(
    const kct_esp_microcontrollers_memory_checkpoint *checkpoint,
    char *buffer,
    size_t capacity);

/// @brief Compare two checkpoints using signed free-memory and largest-block
/// deltas.
/// @details Negative deltas indicate reduced free space, not necessarily leaks.
/// Since-boot minimum free values are not reset by this function.
/// @param before Checkpoint captured before the operation being measured.
/// @param after Checkpoint captured after the operation being measured.
/// @param buffer Caller-owned output buffer.
/// @param capacity Size of the output buffer in bytes.
/// @return ESP_OK on success, or a suitable argument/size error.
esp_err_t kct_esp_microcontrollers_format_memory_change(
    const kct_esp_microcontrollers_memory_checkpoint *before,
    const kct_esp_microcontrollers_memory_checkpoint *after,
    char *buffer,
    size_t capacity);

/// @brief Minimum free memory required before a costly operation.
/// @details All limits are optional. Zero disables the corresponding check.
typedef struct {
    size_t minimum_internal_free_bytes; ///< Available internal heap.
    size_t minimum_dma_largest_block_bytes; ///< Contiguous DMA memory.
    size_t minimum_psram_free_bytes; ///< Free allocator-visible PSRAM.
    /// @brief Largest contiguous internal eight-bit memory block.
    size_t minimum_internal_largest_block_bytes;
    /// @brief Total free DMA-capable internal memory.
    size_t minimum_dma_free_bytes;
    /// @brief Largest contiguous external memory block.
    size_t minimum_psram_largest_block_bytes;
} kct_esp_microcontrollers_memory_budget;

/// @brief Check a memory budget without capturing or allocating memory.
/// @return ESP_OK if every requested limit is met, otherwise
/// ESP_ERR_NO_MEM or ESP_ERR_INVALID_ARG.
esp_err_t kct_esp_microcontrollers_check_memory_budget(
    const kct_esp_microcontrollers_memory_checkpoint *checkpoint,
    const kct_esp_microcontrollers_memory_budget *budget);

/// @brief Requirements for a temporary, adaptively sized memory buffer.
/// @details All sizes are bytes. Zero reserve permits using the reported
/// free space; an alignment of one allows any byte count. Set a reserve to
/// protect RAM needed by other tasks. This structure never owns memory.
typedef struct {
    size_t preferred_bytes; ///< Maximum useful allocation for this operation.
    size_t minimum_bytes; ///< Smallest buffer that can complete the operation.
    size_t alignment_bytes; ///< Length granularity (not pointer alignment).
    size_t free_reserve_bytes; ///< Memory to leave available after allocation.
} kct_esp_microcontrollers_adaptive_buffer_request;

/// @brief Select a safe buffer size using live capability-specific heap data.
/// @details Pass the free bytes and largest contiguous block reported for
/// the SAME heap capabilities as the eventual allocation. The function
/// never allocates; it rounds down to alignment_bytes and caps the result
/// by both contiguous space and free space minus the reserve. It cannot
/// guarantee that a later allocation will succeed, because heap state may
/// change or the allocator may need extra metadata. Callers should retry
/// smaller buffers on allocation failure and preserve existing state if
/// the minimum cannot be obtained.
/// @param free_bytes Free bytes available to the requested heap capabilities.
/// @param largest_block_bytes Largest free contiguous compatible block.
/// @param request Desired size, minimum, alignment and reserved free space.
/// @param selected_bytes Result in bytes; cleared to zero on failure.
/// @return ESP_OK if a usable buffer size was found; ESP_ERR_NO_MEM if not.
esp_err_t kct_esp_microcontrollers_choose_adaptive_buffer_size(
    size_t free_bytes, size_t largest_block_bytes,
    const kct_esp_microcontrollers_adaptive_buffer_request *request,
    size_t *selected_bytes);

/// @brief Format one tagged CSV checkpoint into a caller-owned buffer.
/// @details Output columns are tag, internal_free, dma_free, dma_largest,
/// psram_free. Use only letters, digits, underscore or hyphen in the tag.
esp_err_t kct_esp_microcontrollers_format_memory_csv(
    const char *tag,
    const kct_esp_microcontrollers_memory_checkpoint *checkpoint,
    char *buffer,
    size_t capacity);

/// @brief Stores identity, capabilities, core count, heap metrics, and
/// field-validity state for one chip.
typedef struct {
    /// @brief ESP-IDF chip model reported by the device or companion probe.
    esp_chip_model_t chip_model;
    /// @brief Capabilities supplied by ESP-IDF or a registered probe.
    uint32_t available_feature_flags;
    /// @brief Application-maintained intent flags, not driver state.
    uint32_t enabled_feature_flags;
    /// @brief Provenance of available_feature_flags.
    kct_esp_microcontrollers_feature_source feature_source;
    /// @brief Available flash and heap measurements.
    kct_esp_microcontrollers_memory_information memory;
    uint32_t free_heap_bytes; ///< Current free heap reported by the device.
    uint32_t minimum_free_heap_bytes; ///< Since-boot minimum free heap.
    /// @brief Fields containing measured or verified data.
    uint32_t valid_information_flags;
    /// @brief Silicon revision reported by the source transport.
    uint16_t chip_revision;
    /// @brief Number of processor cores reported by the device.
    uint8_t processor_core_count;
    /// @brief True when the record contains a successfully identified
    /// microcontroller.
    bool detected;
} kct_esp_microcontrollers_device_snapshot;

/// @brief Stores the primary chip, optional companion chip, and
/// companion-search outcome.
typedef struct {
    /// @brief Snapshot for the chip running the current ESP-IDF application.
    kct_esp_microcontrollers_device_snapshot primary_microcontroller;
    /// @brief Snapshot for the externally connected co-processor, when found.
    kct_esp_microcontrollers_device_snapshot companion_microcontroller;
    /// @brief Result category for the optional companion discovery operation.
    kct_esp_microcontrollers_companion_search_status companion_search_status;
    /// @brief ESP-IDF status returned by the companion probe or its validation.
    esp_err_t companion_detection_error;
    /// @brief Number of valid device records: one or two.
    uint8_t detected_microcontroller_count;
    /// @brief True when either detected device has fewer than two cores.
    bool has_single_core_microcontroller;
    /// @brief True when the primary ESP32-P4 requires an external companion
    /// search.
    bool companion_detection_required;
    /// @brief True after a companion probe invocation has been made.
    bool companion_detection_attempted;
    /// @brief True only after the application declares the transport
    /// operational.
    bool companion_probe_ready;
} kct_esp_microcontrollers_snapshot;

/// A board/application-specific probe for the second microcontroller.
/// For ESP32-P4 systems, register a probe before
/// kct_esp_microcontrollers_detect.
/// The probe must populate the companion record and set valid_information_flags
/// for every field it can retrieve. CHIP_MODEL and PROCESSOR_CORE_COUNT are
/// required. No untyped context pointer is used; keep probe state in the
/// application's own typed module or static storage.
typedef esp_err_t (*kct_esp_microcontrollers_companion_probe_function)(
    kct_esp_microcontrollers_device_snapshot
        *companion_microcontroller_snapshot);

/// @brief Registers a typed board-specific companion probe for any supported
/// host chip.
/// @param companion_probe_function Typed board-specific callback that
/// identifies the second microcontroller over its configured transport.
/// @return ESP_OK on success; otherwise an ESP-IDF error code.
esp_err_t kct_esp_microcontrollers_register_companion_probe(
    kct_esp_microcontrollers_companion_probe_function companion_probe_function);

/// @brief Removes the registered companion probe from future detection
/// attempts.
/// @return ESP_OK on success; otherwise an ESP-IDF error code.
esp_err_t kct_esp_microcontrollers_unregister_companion_probe(void);

/// Detects the primary chip and optionally invokes a registered, ready
/// companion probe on any supported chip. ESP32-P4 still requires an external
/// radio if wireless connectivity is needed. A missing/unavailable companion
/// does not make rimary detection fail; inspect companion_search_status and
/// companion_detection_error in the returned snapshot.
/// @param microcontroller_snapshot Output or input/output snapshot containing
/// the detected primary and companion devices.
esp_err_t kct_esp_microcontrollers_detect(kct_esp_microcontrollers_snapshot
    *microcontroller_snapshot);

/// @brief Attempts companion discovery after the application marks its
/// transport ready.
/// @param microcontroller_snapshot Snapshot produced by a previous primary
/// detection call.
/// @return ESP_OK when a companion is identified, or an ESP-IDF error code when
/// discovery fails.
esp_err_t kct_esp_microcontrollers_search_for_companion(
    kct_esp_microcontrollers_snapshot *microcontroller_snapshot);

/// @brief Mark a registered companion transport ready or unavailable.
/// @details Nothing is probed until readiness has been set to true. A retry may
/// be made after the application initialises the relevant SPI, SDIO or UART
/// bus.
/// @param ready True only when the registered probe can safely communicate.
/// @return ESP_OK, or ESP_ERR_INVALID_STATE when no callback is registered.
esp_err_t kct_esp_microcontrollers_set_companion_probe_ready(bool ready);

/// @brief Read detailed memory information from a detected primary
/// microcontroller.
/// @param snapshot Snapshot produced by kct_esp_microcontrollers_detect.
/// @param information Caller-owned output structure.
/// @return ESP_OK or ESP_ERR_INVALID_ARG.
esp_err_t kct_esp_microcontrollers_get_memory_information(
    const kct_esp_microcontrollers_snapshot *snapshot,
    kct_esp_microcontrollers_memory_information *information);

/// @brief Refresh dynamic heap information without repeating hardware
/// discovery.
/// @note Flash and chip identity remain unchanged; stored intent flags are
/// retained.
/// @param snapshot Snapshot produced by a successful detection call.
/// @return ESP_OK or ESP_ERR_INVALID_ARG.
esp_err_t kct_esp_microcontrollers_refresh_runtime_information(
    kct_esp_microcontrollers_snapshot *snapshot);

/// @brief Get a capability state without implying that any radio driver is
/// running.
/// @param device Detected chip record with valid capability information.
/// @param feature A single feature bit from kct_esp_microcontrollers_feature.
/// @return Support and application-intent status, or UNKNOWN when not known.
kct_esp_microcontrollers_capability_status
    kct_esp_microcontrollers_get_capability_status(
    const kct_esp_microcontrollers_device_snapshot *device,
    kct_esp_microcontrollers_feature feature);

/// @brief Check whether a GPIO is available on the actual ESP-IDF target.
/// @param gpio GPIO number to inspect, never an arbitrary board-pin label.
/// @param output_required True when the signal must be driven as an output.
/// @return true only when the active ESP-IDF target supports the requested
/// direction.
bool kct_esp_microcontrollers_gpio_is_usable(gpio_num_t gpio,
    bool output_required);

/// @brief Format a non-identifying diagnostic summary without requiring
/// logging.
/// @param snapshot Detected primary microcontroller snapshot.
/// @param buffer Caller-owned character buffer.
/// @param capacity Total buffer capacity including the trailing null character.
/// @return ESP_OK, ESP_ERR_INVALID_ARG or ESP_ERR_INVALID_SIZE.
esp_err_t kct_esp_microcontrollers_format_diagnostic(
    const kct_esp_microcontrollers_snapshot *snapshot,
    char *buffer,
    size_t capacity);

/// @brief Checks whether a detected microcontroller provides every requested
/// capability.
/// @param microcontroller_device_snapshot Detected device record whose
/// capabilities are to be inspected or changed.
/// @param required_feature_flags Bitwise combination of capabilities that must
/// be present on the selected device.
/// @return ESP_OK on success; otherwise an ESP-IDF error code.
esp_err_t kct_esp_microcontrollers_validate_required_features(
    const kct_esp_microcontrollers_device_snapshot
        *microcontroller_device_snapshot,
    uint32_t required_feature_flags);

/// @brief Records application intent for a supported feature; does not start a
/// driver.
/// @param microcontroller_device_snapshot Detected device record whose
/// capabilities are to be inspected or changed.
/// @param feature Single capability flag to enable, disable, or query.
/// @return ESP_OK on success; otherwise an ESP-IDF error code.
esp_err_t kct_esp_microcontrollers_enable_feature(
    kct_esp_microcontrollers_device_snapshot *microcontroller_device_snapshot,
    kct_esp_microcontrollers_feature feature);

/// @brief Clears a recorded application-intent flag; does not stop a driver.
/// @param microcontroller_device_snapshot Detected device record whose
/// capabilities are to be inspected or changed.
/// @param feature Single capability flag to enable, disable, or query.
/// @return ESP_OK on success; otherwise an ESP-IDF error code.
esp_err_t kct_esp_microcontrollers_disable_feature(
    kct_esp_microcontrollers_device_snapshot *microcontroller_device_snapshot,
    kct_esp_microcontrollers_feature feature);

/// @brief Checks whether one capability is marked as available for the detected
/// device.
/// @param microcontroller_device_snapshot Detected device record whose
/// capabilities are to be inspected or changed.
/// @param feature Single capability flag to enable, disable, or query.
/// @return true when the requested capability or validation condition is
/// satisfied.
bool kct_esp_microcontrollers_feature_is_available(
    const kct_esp_microcontrollers_device_snapshot
        *microcontroller_device_snapshot,
    kct_esp_microcontrollers_feature feature);

/// @brief Returns a stable human-readable name for a chip model.
/// @return A pointer to a static, read-only name string.
const char *kct_esp_microcontrollers_get_model_name(esp_chip_model_t
    chip_model);

/// @brief Returns a stable human-readable name for a companion-search state.
/// @return A pointer to a static, read-only name string.
const char *kct_esp_microcontrollers_get_companion_search_status_name(
    kct_esp_microcontrollers_companion_search_status companion_search_status);

// End of file.
