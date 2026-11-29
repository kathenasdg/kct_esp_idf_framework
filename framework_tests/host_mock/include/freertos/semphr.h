///
/// @file semphr.h
///
/// @brief Host recursive mutex API for testing display operation serialization.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once
// Semaphore handles are harness-controlled doubles; lock ownership is checked
// by the corresponding test source.

/// @brief Validate that FreeRTOS.h has already declared its include-order
/// sentinel.
/// @details This is a C compile-time check, not a preprocessor definition.
_Static_assert(KCT_MOCK_FREERTOS_INCLUDED == 1,
    "include FreeRTOS.h before semphr.h");

#include <stdint.h>

/// @brief Semaphore instances wrap pthread recursive mutexes in host tests.
typedef struct kct_mock_semaphore *SemaphoreHandle_t;

/// @brief Acquire, release and destroy test recursive mutexes.
/// @details Thread-local lock-depth accounting verifies that whole display
/// draw operations remain serialized even when they use nested calls.
SemaphoreHandle_t xSemaphoreCreateRecursiveMutex(void);
int xSemaphoreTakeRecursive(SemaphoreHandle_t semaphore, uint32_t ticks);
int xSemaphoreGiveRecursive(SemaphoreHandle_t semaphore);
void vSemaphoreDelete(SemaphoreHandle_t semaphore);

/// @brief Binary completion semaphore for the test PCM writer task.
SemaphoreHandle_t xSemaphoreCreateBinary(void);
int xSemaphoreTake(SemaphoreHandle_t semaphore, uint32_t ticks);
int xSemaphoreGive(SemaphoreHandle_t semaphore);

// End of file.
