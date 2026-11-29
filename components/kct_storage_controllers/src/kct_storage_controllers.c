///
/// @file kct_storage_controllers.c
///
/// @brief Lightweight storage facade for application code.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include "kct_storage_controllers.h"

/// @brief Use the build-selected MCU-board YAML to mount the SD card.
esp_err_t kct_storage_controllers_initialize(kct_storage_controllers *storage)
{
    if(storage == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    return kct_storage_controllers_sdcard_initialize_from_build_profile(
        &storage->sdcard);
}

/// @brief Use a caller-provided pin mapping instead of the YAML selection.
esp_err_t kct_storage_controllers_initialize_with_configuration(
    kct_storage_controllers *storage,
    const kct_storage_controllers_sdcard_configuration *configuration)
{
    if(storage == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    return kct_storage_controllers_sdcard_initialize(&storage->sdcard,
        configuration);
}

/// @brief Release only storage resources owned by this instance.
esp_err_t kct_storage_controllers_deinitialize(kct_storage_controllers *storage)
{
    if(storage == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    return kct_storage_controllers_sdcard_deinitialize(&storage->sdcard);
}

/// @brief Write a named text file to the mounted SD card.
esp_err_t kct_storage_controllers_set(
    const kct_storage_controllers *storage,
    const char *filename,
    const char *contents)
{
    if(storage == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    return kct_storage_controllers_sdcard_set(&storage->sdcard, filename,
        contents);
}

/// @brief Use the optional staged-write path without additional state.
esp_err_t kct_storage_controllers_set_durable(
    const kct_storage_controllers *storage,
    const char *filename,
    const char *contents)
{
    if(storage == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    return kct_storage_controllers_sdcard_set_durable(
        &storage->sdcard, filename, contents);
}

/// @brief Read a named text file into an application buffer.
esp_err_t kct_storage_controllers_get(
    const kct_storage_controllers *storage,
    const char *filename,
    char *contents,
    size_t capacity)
{
    if(storage == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    return kct_storage_controllers_sdcard_get(&storage->sdcard, filename,
        contents,
        capacity);
}

/// @brief Return the active SD-card mount path without allocating a string.
const char *kct_storage_controllers_get_mount_point(
    const kct_storage_controllers *storage)
{
    if(storage == NULL) {
        return NULL;
    }

    return kct_storage_controllers_sdcard_get_mount_point(&storage->sdcard);
}

/// @brief Get the mounted/unmounted state of the SD-card backend.
kct_storage_controllers_sdcard_status kct_storage_controllers_get_status(
    const kct_storage_controllers *storage)
{
    return kct_storage_controllers_sdcard_get_status(
        storage != NULL ? &storage->sdcard : NULL);
}

/// @brief Open a file for binary streaming through the simple storage API.
esp_err_t kct_storage_controllers_stream_open(
    kct_storage_controllers *storage,
    kct_storage_controllers_stream *stream,
    const char *filename,
    kct_storage_controllers_stream_mode mode)
{
    if(storage == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    return kct_storage_controllers_sdcard_stream_open(
        &storage->sdcard, stream, filename, mode);
}

/// @brief Read data from an open stream.
esp_err_t kct_storage_controllers_stream_read(
    kct_storage_controllers_stream *stream,
    uint8_t *data,
    size_t capacity,
    size_t *bytes_read)
{
    return kct_storage_controllers_sdcard_stream_read(
        stream, data, capacity, bytes_read);
}

/// @brief Write data to an open stream.
esp_err_t kct_storage_controllers_stream_write(
    kct_storage_controllers_stream *stream,
    const uint8_t *data,
    size_t length)
{
    return kct_storage_controllers_sdcard_stream_write(
        stream, data, length);
}

/// @brief Release a stream before the mounted SD card is deinitialised.
esp_err_t kct_storage_controllers_stream_close(
    kct_storage_controllers_stream *stream)
{
    return kct_storage_controllers_sdcard_stream_close(stream);
}

// End of file.
