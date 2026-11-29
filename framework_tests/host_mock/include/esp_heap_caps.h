///
/// @file esp_heap_caps.h
///
/// @brief Host allocation mock declarations for DMA buffer ownership tests.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once
// Capability-aware allocation functions are replaced by host instrumentation to
// track limits, ownership and freeing.

#include <stddef.h>
#include <stdint.h>

/// @brief Heap capability flags are accepted but not enforced on the host.
enum {
    MALLOC_CAP_DMA = 1,
    MALLOC_CAP_INTERNAL = 2,
    MALLOC_CAP_8BIT = 4,
    MALLOC_CAP_SPIRAM = 8
};

/// @brief Allocate and release mock DMA-capable buffers using the host heap.
/// @details Allocation ownership and cleanup are tested, not DMA alignment or
/// physical memory location.
uint8_t *heap_caps_malloc(size_t bytes, unsigned caps);
void heap_caps_free(uint8_t *ptr);

/// @brief Query mock allocator limits based on requested memory capability.
size_t heap_caps_get_total_size(uint32_t capabilities);
size_t heap_caps_get_free_size(uint32_t capabilities);
size_t heap_caps_get_largest_free_block(uint32_t capabilities);
size_t heap_caps_get_minimum_free_size(uint32_t capabilities);

// End of file.
