///
/// @file kct_storage_controllers_settings.c
///
/// @brief Save small flash settings while retaining a previous valid copy.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "nvs.h"
#include "nvs_flash.h"

#include "kct_storage_controllers_settings.h"

enum { KCT_SETTINGS_BYTES = KCT_STORAGE_CONTROLLERS_SETTINGS_MAX_BYTES };

/// @brief Fixed record length lets NVS reject incomplete records.
typedef struct {
    uint32_t sequence;
    uint16_t payload_length_bytes;
    uint8_t payload[KCT_SETTINGS_BYTES];
    uint8_t reserved[2];
    uint32_t checksum;
} kct_settings_record;

_Static_assert(sizeof(kct_settings_record) == 140u,
    "Unexpected settings record size");
_Static_assert(offsetof(kct_settings_record, payload) == 6u,
    "Unexpected settings payload offset");
_Static_assert(offsetof(kct_settings_record, reserved) == 134u,
    "Unexpected settings reserved offset");
_Static_assert(offsetof(kct_settings_record, checksum) == 136u,
    "Unexpected settings checksum offset");

/// @brief Update a CRC one byte at a time; no lookup table or heap memory.
static uint32_t kct_settings_crc_byte(uint32_t crc, uint8_t value)
{
    crc ^= value;
    for(unsigned int index = 0u; index < 8u; index++) {
        crc = (crc & 1u) != 0u ? (crc >> 1u) ^ UINT32_C(0xEDB88320) :
            crc >> 1u;
    }

    return crc;
}

/// @brief Cover all meaningful fields but not reserved bytes.
static uint32_t kct_settings_checksum(const kct_settings_record *record)
{
    uint32_t crc = UINT32_MAX;
    for(size_t index = 0u; index < 4u; index++) {
        crc = kct_settings_crc_byte(crc,
            (uint8_t)(record->sequence >> (index * 8u)));
    }
    crc = kct_settings_crc_byte(crc, (uint8_t)record->payload_length_bytes);
    crc = kct_settings_crc_byte(crc, (uint8_t)(record->payload_length_bytes
        >> 8u));
    for(size_t index = 0u; index < record->payload_length_bytes; index++) {
        crc = kct_settings_crc_byte(crc, record->payload[index]);
    }

    return crc ^ UINT32_MAX;
}

static bool kct_settings_valid(const kct_settings_record *record)
{
    return record->payload_length_bytes <= KCT_SETTINGS_BYTES &&
        record->checksum == kct_settings_checksum(record);
}

/// @brief Compare wrapped generation counters without signed overflow.
static bool kct_settings_newer(uint32_t first, uint32_t second)
{
    const uint32_t difference = first - second;

    return difference != 0u && difference < UINT32_C(0x80000000);
}

/// @brief Read a slot if its length and checksum are both correct.
static bool kct_settings_read_slot(nvs_handle_t handle, const char *key,
    kct_settings_record *record)
{
    size_t size = sizeof(*record);
    *record = (kct_settings_record){0};

    return nvs_get_blob(handle, key, (uint8_t *)record, &size) == ESP_OK &&
        size == sizeof(*record) && kct_settings_valid(record);
}

/// @brief The caller supplies a namespace, not an arbitrary NVS key.
static esp_err_t kct_settings_open(const char *name,
    nvs_open_mode_t mode, nvs_handle_t *handle)
{
    if(name == NULL || name[0] == '\0' || strlen(name) > 15u) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t result = nvs_flash_init();
    if(result != ESP_OK) {
        return result;
    }

    return nvs_open(name, mode, handle);
}

esp_err_t kct_storage_controllers_settings_save(
    const char *namespace_name, const uint8_t *data, size_t length)
{
    if(length != 0u && data == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if(length > KCT_SETTINGS_BYTES) {
        return ESP_ERR_INVALID_SIZE;
    }

    nvs_handle_t handle = 0;
    esp_err_t result = kct_settings_open(namespace_name, NVS_READWRITE,
        &handle);
    if(result != ESP_OK) {
        return result;
    }

    kct_settings_record first = {0};
    kct_settings_record second = {0};
    const bool has_first = kct_settings_read_slot(handle, "slot_a", &first);
    const bool has_second = kct_settings_read_slot(handle, "slot_b", &second);
    const bool first_is_newer = has_first && (!has_second ||
        kct_settings_newer(first.sequence, second.sequence));
    const uint32_t next_sequence = first_is_newer ? first.sequence + 1u :
        has_second ? second.sequence + 1u : 1u;
    const char *target = first_is_newer ? "slot_b" : "slot_a";
    kct_settings_record record = {0};
    record.sequence = next_sequence;

    record.payload_length_bytes = (uint16_t)length;
    if(length != 0u) {
        memcpy(record.payload, data, length);
    }

    record.checksum = kct_settings_checksum(&record);
    result = nvs_set_blob(handle, target, (const uint8_t *)&record,
        sizeof(record));
    if(result == ESP_OK) {
        result = nvs_commit(handle);
    }
    nvs_close(handle);

    return result;
}

esp_err_t kct_storage_controllers_settings_load(
    const char *namespace_name, uint8_t *data, size_t capacity,
    size_t *length)
{
    if(length == NULL || (capacity > 0u && data == NULL)) {
        return ESP_ERR_INVALID_ARG;
    }
    *length = 0u;

    nvs_handle_t handle = 0;
    esp_err_t result = kct_settings_open(namespace_name, NVS_READONLY,
        &handle);
    if(result == ESP_ERR_NVS_NOT_FOUND) {
        // Loading a new namespace means no settings have been saved yet.
        return ESP_ERR_NOT_FOUND;
    }

    if(result != ESP_OK) {
        return result;
    }

    kct_settings_record first = {0};
    kct_settings_record second = {0};
    const bool has_first = kct_settings_read_slot(handle, "slot_a", &first);
    const bool has_second = kct_settings_read_slot(handle, "slot_b", &second);
    nvs_close(handle);
    if(!has_first && !has_second) {
        return ESP_ERR_NOT_FOUND;
    }

    const kct_settings_record *newest = has_first && (!has_second ||
        kct_settings_newer(first.sequence, second.sequence)) ?
        &first : &second;
    *length = newest->payload_length_bytes;
    if(newest->payload_length_bytes > capacity) {
        return ESP_ERR_INVALID_SIZE;
    }

    if(newest->payload_length_bytes != 0u) {
        memcpy(data, newest->payload, newest->payload_length_bytes);
    }

    return ESP_OK;
}

// End of file.
