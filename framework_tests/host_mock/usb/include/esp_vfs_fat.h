///
/// @file esp_vfs_fat.h
///
/// @brief USB-only mock reproducing the ESP-IDF FAT header include-order issue.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///
#pragma once
// USB FAT registration here is a controllable mount event rather than a real
// filesystem driver.

#include <stddef.h>

#include "esp_err.h"

// Deliberately do not include <stdbool.h> here. In ESP-IDF 6.1, a header
// reached through esp_vfs_fat.h uses bool without making it available first.
// The USB backend must explicitly include <stdbool.h> before this header.
typedef struct {
    bool format_if_mount_failed;
    int max_files;
    size_t allocation_unit_size;
} esp_vfs_fat_mount_config_t;

// End of file.
