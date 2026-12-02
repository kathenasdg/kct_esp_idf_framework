///
/// @file test_settings.c
///
/// @brief Verify checksummed two-copy NVS settings and interrupted writes.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

// Back settings storage with two in-memory slots and injectable NVS errors. A
// damaged newest record must not hide an older valid value.
// Two small NVS slots model an older committed settings record and a newer
// pending record. Corruption and write/commit failures must not discard the
// last valid settings copy or expose an uncommitted value.

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "nvs.h"
#include "nvs_flash.h"
#include "kct_storage_controllers_settings.h"

enum { KCT_MOCK_NVS_BYTES = 160 };

typedef struct {
    uint8_t data[KCT_MOCK_NVS_BYTES];
    size_t length;
    bool valid;
} mock_slot;

static mock_slot saved[2];
static mock_slot pending;
static int pending_index;
static bool write_fails;
static bool commit_fails;

/// @details Pretend the flash service is available without creating a real
/// partition.
esp_err_t nvs_flash_init(void)
{
    return ESP_OK;
}

/// @details Validate namespace access and supply one deterministic fake NVS
/// handle.
esp_err_t nvs_open(const char *name, nvs_open_mode_t mode,
    nvs_handle_t *handle)
{
    assert(name != NULL && mode <= NVS_READWRITE);
    if(mode == NVS_READONLY && !saved[0].valid && !saved[1].valid) {
        return ESP_ERR_NVS_NOT_FOUND;
    }
    *handle = 1u;
    return ESP_OK;
}

/// @details Resolve each journal key to one of the two independently stored
/// records.
static int slot_number(const char *key)
{
    return strcmp(key, "slot_a") == 0 ? 0 : 1;
}

/// @details Return committed record bytes only; prevent reads of an incomplete
/// write.
esp_err_t nvs_get_blob(nvs_handle_t handle, const char *key,
    uint8_t *bytes, size_t *length)
{
    assert(handle == 1u && length != NULL);
    const mock_slot *slot = &saved[slot_number(key)];
    if(!slot->valid) {
        return ESP_ERR_NOT_FOUND;
    }
    if(*length < slot->length) {
        return ESP_ERR_INVALID_SIZE;
    }
    memcpy(bytes, slot->data, slot->length);
    *length = slot->length;
    return ESP_OK;
}

/// @details Stage new bytes separately from committed records and permit
/// injected failure.
esp_err_t nvs_set_blob(nvs_handle_t handle, const char *key,
    const uint8_t *bytes, size_t length)
{
    assert(handle == 1u && bytes != NULL);
    if(write_fails) {
        return ESP_FAIL;
    }
    assert(length <= KCT_MOCK_NVS_BYTES);
    pending_index = slot_number(key);
    pending.valid = true;
    pending.length = length;
    memcpy(pending.data, bytes, length);
    return ESP_OK;
}

/// @details Promote the pending value only after a successful simulated
/// transaction.
esp_err_t nvs_commit(nvs_handle_t handle)
{
    assert(handle == 1u);
    if(commit_fails) {
        pending.valid = false;
        return ESP_FAIL;
    }
    assert(pending.valid);
    saved[pending_index] = pending;
    pending.valid = false;
    return ESP_OK;
}

/// @details Finish a mock NVS transaction without invalidating committed
/// records.
void nvs_close(nvs_handle_t handle)
{
    assert(handle == 1u);
}

/// @details Confirm last-good recovery after corrupt records, failed writes and
/// failed commits.
int main(void)
{
    // Write successive snapshots, corrupt the newest, and
    // confirm fallback to the older verified settings record.
    uint8_t data[128] = {0};
    size_t count = 0u;
    assert(kct_storage_controllers_settings_load("settings", data,
        sizeof(data), &count) == ESP_ERR_NOT_FOUND);
    const uint8_t first[] = {1u, 2u, 3u};
    const uint8_t second[] = {5u, 6u, 7u, 8u};
    assert(kct_storage_controllers_settings_save("settings", first,
        sizeof(first)) == ESP_OK);
    assert(kct_storage_controllers_settings_save("settings", second,
        sizeof(second)) == ESP_OK);
    assert(kct_storage_controllers_settings_load("settings", data,
        sizeof(data), &count) == ESP_OK);
    assert(count == sizeof(second) && memcmp(data, second, count) == 0);
    // The old format allowed arbitrary padding bytes; retain compatibility.
    assert(saved[0].length == 140u && saved[1].length == 140u);
    assert(saved[1].data[134] == 0u && saved[1].data[135] == 0u);
    saved[1].data[134] = 0xA5u;
    saved[1].data[135] = 0x5Au;
    assert(kct_storage_controllers_settings_load("settings", data,
        sizeof(data), &count) == ESP_OK);
    assert(count == sizeof(second) && memcmp(data, second, count) == 0);
    // Corrupt only the newest copy. The older checksum is still intact.
    // Corrupt a single byte without destroying the older valid slot.
    saved[1].data[6] ^= 0x40u;
    assert(kct_storage_controllers_settings_load("settings", data,
        sizeof(data), &count) == ESP_OK);
    assert(count == sizeof(first) && memcmp(data, first, count) == 0);
    write_fails = true;
    assert(kct_storage_controllers_settings_save("settings", second,
        sizeof(second)) == ESP_FAIL);
    write_fails = false;
    // Failed durability confirmation must not expose a partial update.
    commit_fails = true;
    assert(kct_storage_controllers_settings_save("settings", second,
        sizeof(second)) == ESP_FAIL);
    commit_fails = false;
    assert(kct_storage_controllers_settings_load("settings", data,
        sizeof(data), &count) == ESP_OK);
    assert(memcmp(data, first, count) == 0);
    assert(kct_storage_controllers_settings_load("settings", data,
        2u, &count) == ESP_ERR_INVALID_SIZE);
    assert(count == sizeof(first));
    assert(kct_storage_controllers_settings_save("too_long_namespace",
        first, sizeof(first)) == ESP_ERR_INVALID_ARG);
    // Flash records use a smaller, separate limit than file transfers.
    uint8_t oversized_value[KCT_STORAGE_CONTROLLERS_SETTINGS_MAX_BYTES + 1u]
        = {0};
    assert(kct_storage_controllers_settings_save("settings",
        oversized_value, sizeof(oversized_value)) == ESP_ERR_INVALID_SIZE);
    assert(kct_storage_controllers_settings_save("settings", NULL,
        1u) == ESP_ERR_INVALID_ARG);
    assert(kct_storage_controllers_settings_save("settings",
        oversized_value, KCT_STORAGE_CONTROLLERS_SETTINGS_MAX_BYTES) ==
        ESP_OK);
    assert(kct_storage_controllers_settings_load("settings", data,
        sizeof(data), &count) == ESP_OK);
    assert(count == KCT_STORAGE_CONTROLLERS_SETTINGS_MAX_BYTES);
    return 0;
}

// End of file.
