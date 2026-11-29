///
/// @file esp_rom_sys.h
///
/// @brief Host ROM microsecond delay declaration for reset-sequence validation.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once
// ROM delays are logged or skipped in host tests; no microsecond timing
// guarantee is implied.

#include <stdint.h>

/// @brief Record or ignore microsecond delays; no real-time sleeping is
/// required.
/// @details Reset tests check the requested duration via an event recorder.
void esp_rom_delay_us(uint32_t microseconds);

// End of file.
