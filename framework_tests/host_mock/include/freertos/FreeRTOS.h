///
/// @file FreeRTOS.h
///
/// @brief Host FreeRTOS constants and include-order sentinel for display tests.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once
// FreeRTOS types and constants are reduced for native compilation. They do not
// implement an RTOS scheduler.

#include <stdint.h>

/// @brief Compile-time sentinel for the semaphore mock include-order check.
enum { KCT_MOCK_FREERTOS_INCLUDED = 1 };

/// @brief FreeRTOS Boolean true value, represented without a global variable.
enum { pdTRUE = 1, pdFALSE = 0, pdPASS = 1 };

// Allow the same affinity tests to represent dual-core and single-core builds.
#ifndef configNUMBER_OF_CORES
#define configNUMBER_OF_CORES 2
#endif

enum { tskNO_AFFINITY = 2147483647 };

// The host mock uses a one-millisecond scheduler tick.
enum { portTICK_PERIOD_MS = 1 };

/// @brief Match the integer wait duration used by native FreeRTOS calls.
typedef uint32_t TickType_t;

/// @brief Maximum scheduler wait duration; uint32_t avoids enum range limits.
static const uint32_t portMAX_DELAY = UINT32_MAX;

static inline uint32_t pdMS_TO_TICKS(uint32_t milliseconds)
{
    return milliseconds;
}

/// @brief Minimal critical sections for serial, deterministic probe testing.
typedef int portMUX_TYPE;

#define portMUX_INITIALIZER_UNLOCKED 0
static inline void kct_host_mock_critical_section(portMUX_TYPE *lock
    __attribute__((unused)))
{
}

#define portENTER_CRITICAL(lock) kct_host_mock_critical_section(lock)
#define portEXIT_CRITICAL(lock) kct_host_mock_critical_section(lock)

// End of file.
