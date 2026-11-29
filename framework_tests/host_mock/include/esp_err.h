///
/// @file esp_err.h
///
/// @brief Host-local ESP-IDF error code definitions used by the regression
/// mocks.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once
// Use a small fixed error-code vocabulary so failures can be compared
// deterministically without an ESP-IDF SDK.

/// @brief Represent ESP-IDF return codes using host integers.
typedef int esp_err_t;

/// @brief Error-code subset exercised by display, touch, SPI and motor tests.
/// @details These values are consistent only within host mocks; do not use this
/// file when building ESP-IDF firmware or asserting a platform error-code ABI.
enum { ESP_OK=0, ESP_FAIL=-1, ESP_ERR_INVALID_ARG=0x102,
    ESP_ERR_INVALID_STATE=0x103,
       ESP_ERR_INVALID_SIZE=0x104, ESP_ERR_NOT_SUPPORTED=0x105,
           ESP_ERR_NO_MEM=0x106,
       ESP_ERR_TIMEOUT=0x107, ESP_ERR_NOT_FINISHED=0x10C,
           ESP_ERR_NOT_FOUND=0x110, ESP_ERR_INVALID_RESPONSE=0x108,
               ESP_ERR_INVALID_CRC=0x109 };

const char *esp_err_to_name(esp_err_t code);

// End of file.
