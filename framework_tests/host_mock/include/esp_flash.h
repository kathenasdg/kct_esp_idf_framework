///
/// @file esp_flash.h
///
/// @brief Simulated flash sizes and probe results for host tests.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once
// Flash capacity is reported by test doubles, allowing discovery logic to be
// checked without touching memory chips.

#include <stdint.h>

#include "esp_err.h"

typedef struct {
    unsigned reserved;
} esp_flash_t;

esp_err_t esp_flash_get_physical_size(esp_flash_t *chip, uint32_t *flash_size);
esp_err_t esp_flash_get_size(esp_flash_t *chip, uint32_t *flash_size);

// End of file.
