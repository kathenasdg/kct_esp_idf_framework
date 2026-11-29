///
/// @file sdspi_host.h
///
/// @brief Host-local subset of ESP-IDF's SD SPI configuration API.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once
// SD-over-SPI configuration is represented only as far as mount and bus
// ownership tests need it.

#include "driver/spi_master.h"
#include "driver/gpio.h"
#include "sdmmc_cmd.h"

/// @brief Device-specific CS and SPI host selection used by the FAT driver.
typedef struct {
    spi_host_device_t host_id;
    gpio_num_t gpio_cs;
} sdspi_device_config_t;

/// @brief Mirror the ESP-IDF default initialisers for the host regression.
#define SDSPI_HOST_DEFAULT() { .slot = SPI2_HOST }
#define SDSPI_DEVICE_CONFIG_DEFAULT() { .host_id = SPI2_HOST, \
    .gpio_cs = GPIO_NUM_NC }

// End of file.
