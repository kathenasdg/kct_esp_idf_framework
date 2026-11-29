///
/// @file kct_storage_controllers_settings.h
///
/// @brief Small settings saved with two checksummed flash records.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once

#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

enum { KCT_STORAGE_CONTROLLERS_SETTINGS_MAX_BYTES = 128 };

/// @brief Save a small value to the default NVS flash partition.
/// @details Two copies protect the previous valid value during an interrupted
/// write. Call only from one task at a time for a given namespace. Never
/// erase the NVS partition automatically after a write or startup error.
/// @param namespace_name A short name (at most 15 characters) for this value.
/// @param data Caller-owned bytes, at most 128.
/// @param length Number of bytes to store.
esp_err_t kct_storage_controllers_settings_save(
    const char *namespace_name, const uint8_t *data, size_t length);

/// @brief Load the newest valid copy without allocating memory.
/// @details A missing or corrupt pair returns ESP_ERR_NOT_FOUND. The output
/// is unchanged if the buffer is too small; length still reports the size.
esp_err_t kct_storage_controllers_settings_load(
    const char *namespace_name, uint8_t *data, size_t capacity,
    size_t *length);

// End of file.
