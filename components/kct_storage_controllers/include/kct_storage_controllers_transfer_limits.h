///
/// @file kct_storage_controllers_transfer_limits.h
///
/// @brief Shared size checks for SD-card and USB file transfers.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once

#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

/// @brief Text calls handle small files; streams handle larger files.
/// @details These are per-call limits, not limits on the size of an SD card. Include one extra
/// byte for the end marker when reading a text file.
enum {
    KCT_STORAGE_CONTROLLERS_MAX_TEXT_BYTES = 65536,
    KCT_STORAGE_CONTROLLERS_MAX_STREAM_BYTES = 65536
};

/// @brief Find the text length without searching beyond the allowed size.
/// @details A text write needs a valid zero-terminated string. The caller must keep the source
/// buffer accessible until the check has finished.
/// @return ESP_ERR_INVALID_SIZE when the text exceeds 64 KiB.
static inline esp_err_t kct_storage_controllers_check_text_size(
    const char *text, size_t *length)
{
    if(text == NULL || length == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    for(size_t index = 0u;
        index <= KCT_STORAGE_CONTROLLERS_MAX_TEXT_BYTES; index++) {
        if(text[index] == '\0') {
            *length = index;
            return ESP_OK;
        }
    }

    return ESP_ERR_INVALID_SIZE;
}

/// @brief Check a caller's text output buffer before accessing a file.
/// @details No text transfer can exceed the limit, including its end marker.
static inline esp_err_t kct_storage_controllers_check_text_capacity(
    const char *data, size_t capacity)
{
    if(data == NULL || capacity == 0u) {
        return ESP_ERR_INVALID_ARG;
    }

    if(capacity > KCT_STORAGE_CONTROLLERS_MAX_TEXT_BYTES + 1u) {
        return ESP_ERR_INVALID_SIZE;
    }

    return ESP_OK;
}

/// @brief Reject an oversized binary request before any file access.
/// @details Empty transfers remain valid. Transfer larger files in chunks.
static inline esp_err_t kct_storage_controllers_check_stream_size(
    const uint8_t *data, size_t length)
{
    if(length != 0u && data == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    return length > KCT_STORAGE_CONTROLLERS_MAX_STREAM_BYTES ?
        ESP_ERR_INVALID_SIZE : ESP_OK;
}

// End of file.
