///
/// @file esp_timer.h
///
/// @brief Minimal host declaration for the simulated motion example.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once
// Test clocks provide controlled tick values, keeping timing assertions
// repeatable across machines.

#include <stdint.h>

/// @brief Report elapsed microseconds on an ESP-IDF target.
int64_t esp_timer_get_time(void);

// End of file.
