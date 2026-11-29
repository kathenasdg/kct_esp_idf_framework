///
/// @file esp_vfs_fat.h
///
/// @brief Minimal FAT mounting API for host SD-card lifecycle tests.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once
// The FAT mount interface is intercepted to test paths and cleanup while real
// file data lives in host folders.

#include <stdbool.h>

#include "esp_err.h"
#include "sdmmc_cmd.h"
#include "driver/sdspi_host.h"

typedef struct {
    bool format_if_mount_failed;
    int max_files;
    size_t allocation_unit_size;
} esp_vfs_fat_mount_config_t;

esp_err_t esp_vfs_fat_sdspi_mount(const char *base_path,
    const sdmmc_host_t *host,
    const sdspi_device_config_t *slot,
    const esp_vfs_fat_mount_config_t *mount,
    sdmmc_card_t **card);

esp_err_t esp_vfs_fat_sdcard_unmount(const char *base_path,
    sdmmc_card_t *card);

// End of file.
