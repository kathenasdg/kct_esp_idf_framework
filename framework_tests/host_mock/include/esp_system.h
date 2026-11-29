///
/// @file esp_system.h
///
/// @brief Host declarations for changing heap measurements.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once
// System heap counters are deterministic fixture values rather than
// measurements of a target device.

#include <stdint.h>

uint32_t esp_get_free_heap_size(void);
uint32_t esp_get_minimum_free_heap_size(void);

// End of file.
