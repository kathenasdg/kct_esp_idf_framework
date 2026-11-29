///
/// @file kct_esp_microcontrollers_memory_diagnostics.c
///
/// @brief Lightweight memory checkpoints for before/after hardware
/// measurements.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <inttypes.h>
#include <string.h>
#include <stdio.h>

#include "esp_heap_caps.h"

#include "kct_esp_microcontrollers.h"

/// @brief Capture heap totals, free bytes, low-water marks and largest free
/// blocks.
esp_err_t kct_esp_microcontrollers_capture_memory_checkpoint(
    kct_esp_microcontrollers_memory_checkpoint *checkpoint)
{
    if(checkpoint == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    const uint32_t internal_capabilities = MALLOC_CAP_INTERNAL |
        MALLOC_CAP_8BIT;
    const uint32_t dma_capabilities = MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA;
    const uint32_t psram_capabilities = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;

    checkpoint->internal_total_bytes =
        heap_caps_get_total_size(internal_capabilities);
    checkpoint->internal_free_bytes =
        heap_caps_get_free_size(internal_capabilities);
    checkpoint->internal_minimum_free_bytes =
        heap_caps_get_minimum_free_size(internal_capabilities);
    checkpoint->internal_largest_block_bytes =
        heap_caps_get_largest_free_block(internal_capabilities);
    checkpoint->dma_total_bytes = heap_caps_get_total_size(dma_capabilities);
    checkpoint->dma_free_bytes = heap_caps_get_free_size(dma_capabilities);
    checkpoint->dma_minimum_free_bytes =
        heap_caps_get_minimum_free_size(dma_capabilities);
    checkpoint->dma_largest_block_bytes =
        heap_caps_get_largest_free_block(dma_capabilities);
    checkpoint->psram_total_bytes =
        heap_caps_get_total_size(psram_capabilities);
    checkpoint->psram_free_bytes = heap_caps_get_free_size(psram_capabilities);
    checkpoint->psram_minimum_free_bytes =
        heap_caps_get_minimum_free_size(psram_capabilities);
    checkpoint->psram_largest_block_bytes =
        heap_caps_get_largest_free_block(psram_capabilities);

    return ESP_OK;
}

/// @brief Format useful allocator figures without owning or allocating text
/// storage.
esp_err_t kct_esp_microcontrollers_format_memory_checkpoint(
    const kct_esp_microcontrollers_memory_checkpoint *checkpoint,
    char *buffer,
    size_t capacity)
{
    if(checkpoint == NULL || buffer == NULL || capacity == 0u) {
        return ESP_ERR_INVALID_ARG;
    }

    const int length = snprintf(buffer, capacity,
        "Internal free/min/largest: %zu/%zu/%zu B; "
        "DMA free/min/largest: %zu/%zu/%zu B; "
        "PSRAM free/min/largest: %zu/%zu/%zu B",
        checkpoint->internal_free_bytes,
        checkpoint->internal_minimum_free_bytes,
        checkpoint->internal_largest_block_bytes,
        checkpoint->dma_free_bytes,
        checkpoint->dma_minimum_free_bytes,
        checkpoint->dma_largest_block_bytes,
        checkpoint->psram_free_bytes,
        checkpoint->psram_minimum_free_bytes,
        checkpoint->psram_largest_block_bytes);

    if(length < 0) {
        return ESP_ERR_INVALID_SIZE;
    }

    const size_t written_length = length;

    return written_length >= capacity ? ESP_ERR_INVALID_SIZE : ESP_OK;
}

/// @brief Format signed changes in free memory and available contiguous
/// allocations.
esp_err_t kct_esp_microcontrollers_format_memory_change(
    const kct_esp_microcontrollers_memory_checkpoint *before,
    const kct_esp_microcontrollers_memory_checkpoint *after,
    char *buffer,
    size_t capacity)
{
    if(before == NULL || after == NULL || buffer == NULL || capacity == 0u) {
        return ESP_ERR_INVALID_ARG;
    }

    // Convert each operand before subtraction. Subtracting size_t values
    // first wraps on 32-bit targets whenever available memory decreases.
    const int64_t internal_before = before->internal_free_bytes;
    const int64_t internal_after = after->internal_free_bytes;
    const int64_t dma_before = before->dma_free_bytes;
    const int64_t dma_after = after->dma_free_bytes;
    const int64_t dma_largest_before = before->dma_largest_block_bytes;
    const int64_t dma_largest_after = after->dma_largest_block_bytes;
    const int64_t psram_before = before->psram_free_bytes;
    const int64_t psram_after = after->psram_free_bytes;
    const int64_t internal_change = internal_after - internal_before;
    const int64_t dma_change = dma_after - dma_before;
    const int64_t dma_contiguous_change =
        dma_largest_after - dma_largest_before;
    const int64_t psram_change = psram_after - psram_before;

    const int length = snprintf(buffer, capacity,
        "Change in free memory: internal %" PRId64 " B; "
        "DMA %" PRId64 " B; largest DMA block %" PRId64 " B; "
        "PSRAM %" PRId64 " B",
        internal_change, dma_change, dma_contiguous_change, psram_change);

    if(length < 0) {
        return ESP_ERR_INVALID_SIZE;
    }

    const size_t written_length = length;

    return written_length >= capacity ? ESP_ERR_INVALID_SIZE : ESP_OK;
}

/// @brief Check available memory before starting an expensive operation.
esp_err_t kct_esp_microcontrollers_check_memory_budget(
    const kct_esp_microcontrollers_memory_checkpoint *checkpoint,
    const kct_esp_microcontrollers_memory_budget *budget)
{
    if(checkpoint == NULL || budget == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if(checkpoint->internal_free_bytes <
        budget->minimum_internal_free_bytes ||
        checkpoint->dma_largest_block_bytes <
        budget->minimum_dma_largest_block_bytes ||
        checkpoint->psram_free_bytes < budget->minimum_psram_free_bytes ||
        checkpoint->internal_largest_block_bytes <
        budget->minimum_internal_largest_block_bytes ||
        checkpoint->dma_free_bytes < budget->minimum_dma_free_bytes ||
        checkpoint->psram_largest_block_bytes <
        budget->minimum_psram_largest_block_bytes) {
        return ESP_ERR_NO_MEM;
    }

    return ESP_OK;
}

/// @brief Select a bounded transfer size without allocating or altering the
/// heap, and leave a specified amount of memory free for other operations.
esp_err_t kct_esp_microcontrollers_choose_adaptive_buffer_size(
    size_t free_bytes, size_t largest_block_bytes,
    const kct_esp_microcontrollers_adaptive_buffer_request *request,
    size_t *selected_bytes)
{
    if(selected_bytes == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    *selected_bytes = 0u;

    if(request == NULL || request->alignment_bytes == 0u ||
        request->minimum_bytes == 0u || request->preferred_bytes == 0u ||
        request->minimum_bytes > request->preferred_bytes) {
        return ESP_ERR_INVALID_ARG;
    }

    // Subtraction only occurs after comparing against the reserve, preventing
    // wraparound on targets with 32-bit size_t.
    if(free_bytes <= request->free_reserve_bytes) {
        return ESP_ERR_NO_MEM;
    }

    size_t usable = free_bytes - request->free_reserve_bytes;
    if(usable > largest_block_bytes) {
        usable = largest_block_bytes;
    }
    if(usable > request->preferred_bytes) {
        usable = request->preferred_bytes;
    }

    // The length of a DMA transfer can require a multiple of four bytes.
    // This check is about length; the heap allocator supplies pointer
    // alignment separately when the requested capabilities require it.
    usable -= usable % request->alignment_bytes;
    if(usable < request->minimum_bytes) {
        return ESP_ERR_NO_MEM;
    }

    *selected_bytes = usable;

    return ESP_OK;
}

/// @brief Output a stable CSV row without keeping a history in heap memory.
esp_err_t kct_esp_microcontrollers_format_memory_csv(
    const char *tag,
    const kct_esp_microcontrollers_memory_checkpoint *checkpoint,
    char *buffer,
    size_t capacity)
{
    if(tag == NULL || checkpoint == NULL || buffer == NULL ||
        capacity == 0u || tag[0] == '\0') {
        return ESP_ERR_INVALID_ARG;
    }

    // Tags are deliberately restricted to prevent malformed CSV output.
    for(size_t index = 0u; tag[index] != '\0'; index++) {
        char character = tag[index];

        if(!((character >= 'a' && character <= 'z') ||
            (character >= 'A' && character <= 'Z') ||
            (character >= '0' && character <= '9') ||
            character == '_' || character == '-')) {
            return ESP_ERR_INVALID_ARG;
        }
    }

    int written = snprintf(buffer, capacity, "%s,%zu,%zu,%zu,%zu",
        tag, checkpoint->internal_free_bytes,
        checkpoint->dma_free_bytes,
        checkpoint->dma_largest_block_bytes,
        checkpoint->psram_free_bytes);

    if(written < 0) {
        return ESP_FAIL;
    }

    size_t required = written;

    return required < capacity ? ESP_OK : ESP_ERR_INVALID_SIZE;
}

// End of file.
