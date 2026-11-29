///
/// @file nvs.h
///
/// @brief Byte-oriented host mock of the ESP-IDF NVS handle interface.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once
// NVS declarations model key/value access; test_settings.c supplies the
// dual-slot, failure-injectable implementation.

#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

enum { ESP_ERR_NVS_NOT_FOUND = 0x1102 };

typedef uint32_t nvs_handle_t;
typedef enum { NVS_READONLY = 0, NVS_READWRITE } nvs_open_mode_t;

esp_err_t nvs_open(const char *name, nvs_open_mode_t mode,
    nvs_handle_t *handle);
esp_err_t nvs_get_blob(nvs_handle_t handle, const char *key,
    uint8_t *bytes, size_t *length);
esp_err_t nvs_set_blob(nvs_handle_t handle, const char *key,
    const uint8_t *bytes, size_t length);
esp_err_t nvs_commit(nvs_handle_t handle);
void nvs_close(nvs_handle_t handle);

// End of file.
