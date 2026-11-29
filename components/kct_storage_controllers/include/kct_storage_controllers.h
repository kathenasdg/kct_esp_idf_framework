///
/// @file kct_storage_controllers.h
///
/// @brief Simple framework-facing storage lifecycle and text file access.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once

#include "kct_storage_controllers_settings.h"
#include "kct_storage_controllers_sdcard.h"

/// @brief Lightweight SD-card facade; USB uses a separate optional object.
/// @note For USB support include kct_storage_controllers_usb.h directly.
/// @details A separate USB object avoids increasing the SD-card RAM footprint.
typedef struct {
    kct_storage_controllers_sdcard sdcard; ///< Current SD-card implementation.
} kct_storage_controllers;

/// @brief Initialise storage from the MCU-board profile selected by YAML.
/// @details Select KCT_MCU_CONTROLLER_BOARDS_DEVICE at CMake configure time.
/// An absent or unknown SD-card pin mapping returns ESP_ERR_NOT_SUPPORTED.
/// @param storage Zero-initialised, caller-owned instance.
/// @return ESP_OK or an ESP-IDF error code.
esp_err_t kct_storage_controllers_initialize(kct_storage_controllers *storage);

/// @brief Initialise storage with an explicit SD-card configuration.
/// @details Advanced applications may choose a different SPI bus or pins.
esp_err_t kct_storage_controllers_initialize_with_configuration(
    kct_storage_controllers *storage,
    const kct_storage_controllers_sdcard_configuration *configuration);

/// @brief Unmount storage and release its owned SPI bus.
esp_err_t kct_storage_controllers_deinitialize(
    kct_storage_controllers *storage);

/// @brief Write or replace up to 64 KiB of text on the mounted device.
esp_err_t kct_storage_controllers_set(
    const kct_storage_controllers *storage,
    const char *filename,
    const char *contents);

/// @brief Stage and synchronise a file before best-effort publication.
/// @warning FAT media cannot guarantee power-loss atomicity, and replacing an
/// existing file depends on the ESP-IDF FAT rename setting.
esp_err_t kct_storage_controllers_set_durable(
    const kct_storage_controllers *storage,
    const char *filename,
    const char *contents);

/// @brief Read up to 64 KiB of text, without silent truncation.
esp_err_t kct_storage_controllers_get(
    const kct_storage_controllers *storage,
    const char *filename,
    char *contents,
    size_t capacity);

/// @brief Return the mounted filesystem path, or NULL when unmounted.
const char *kct_storage_controllers_get_mount_point(
    const kct_storage_controllers *storage);

/// @brief Lightweight file stream, borrowed from the storage component.
typedef kct_storage_controllers_sdcard_stream kct_storage_controllers_stream;

typedef kct_storage_controllers_sdcard_stream_mode
    kct_storage_controllers_stream_mode;

/// @brief Mount-state report, not card-detection circuitry.
kct_storage_controllers_sdcard_status kct_storage_controllers_get_status(
    const kct_storage_controllers *storage);

/// @brief Open a binary stream using the selected SD-card backend.
esp_err_t kct_storage_controllers_stream_open(
    kct_storage_controllers *storage,
    kct_storage_controllers_stream *stream,
    const char *filename,
    kct_storage_controllers_stream_mode mode);

/// @brief Read up to 64 KiB per call into a caller-owned buffer.
esp_err_t kct_storage_controllers_stream_read(
    kct_storage_controllers_stream *stream,
    uint8_t *data,
    size_t capacity,
    size_t *bytes_read);

/// @brief Write up to 64 KiB per call to a writable stream.
esp_err_t kct_storage_controllers_stream_write(
    kct_storage_controllers_stream *stream,
    const uint8_t *data,
    size_t length);

/// @brief Close a stream before deinitialising the owning storage device.
esp_err_t kct_storage_controllers_stream_close(
    kct_storage_controllers_stream *stream);

// End of file.
