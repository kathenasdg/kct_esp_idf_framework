///
/// @file nvs_flash.h
///
/// @brief Host mock for flash-backed NVS startup.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once
// Flash initialisation succeeds or fails according to the settings fixture, not
// any actual partition layout.

#include "esp_err.h"

esp_err_t nvs_flash_init(void);

// End of file.
