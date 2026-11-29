///
/// @file FreeRTOS.h
///
/// @brief Minimal standalone USB driver host test runtime.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once
// The USB worker fixture uses host synchronisation in place of FreeRTOS
// scheduling.
#include <stdint.h>

typedef uint32_t TickType_t;
typedef int BaseType_t;
enum { pdFALSE = 0, pdTRUE = 1, pdPASS = 1, tskNO_AFFINITY = -1 };
static const TickType_t portMAX_DELAY = UINT32_MAX;
static inline TickType_t pdMS_TO_TICKS(uint32_t milliseconds)
{
    return milliseconds;
}

// End of file.
