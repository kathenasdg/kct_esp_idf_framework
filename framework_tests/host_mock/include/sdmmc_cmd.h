///
/// @file sdmmc_cmd.h
///
/// @brief Minimal SD card and SDSPI host types for host verification.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once
// SD card descriptors are minimal because protocol testing is delegated to host
// mount and bus mocks.

#include "driver/spi_master.h"

typedef struct {
    int mounted_marker;
} sdmmc_card_t;

typedef struct {
    spi_host_device_t slot;
} sdmmc_host_t;

// End of file.
