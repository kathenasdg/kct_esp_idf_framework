///
/// @file esp_chip_info.h
///
/// @brief Deterministic ESP-IDF chip information for host hardware-discovery
/// tests.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once
// Feature bits are synthetic inputs to capability discovery. They are not read
// from the machine running the tests.

#include <stdint.h>

typedef enum {
    CHIP_ESP32, CHIP_ESP32S2, CHIP_ESP32S3, CHIP_ESP32C2,
    CHIP_ESP32C3, CHIP_ESP32C5, CHIP_ESP32C6, CHIP_ESP32C61,
    CHIP_ESP32H2, CHIP_ESP32P4, CHIP_ESP32H21, CHIP_ESP32H4,
    CHIP_ESP32S31, CHIP_POSIX_LINUX
} esp_chip_model_t;

enum {
    CHIP_FEATURE_WIFI_BGN = 1u << 0,
    CHIP_FEATURE_BLE = 1u << 1,
    CHIP_FEATURE_BT = 1u << 2,
    CHIP_FEATURE_IEEE802154 = 1u << 3
};

typedef struct {
    esp_chip_model_t model;
    uint32_t features;
    uint16_t revision;
    uint8_t cores;
} esp_chip_info_t;

void esp_chip_info(esp_chip_info_t *information);

// End of file.
