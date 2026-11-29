///
/// @file esp_log.h
///
/// @brief Suppress log output for deterministic host tests only.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once
// ESP logging is reduced to harmless host-side declarations; tests assert
// return values rather than terminal wording.

#include <stdio.h>

#define ESP_LOGI(tag, ...) \
    do { \
        if(0) { \
            printf("%s", tag); \
            printf(__VA_ARGS__); \
        } \
    } while(0)
#define ESP_LOGW(tag, ...) \
    do { \
        if(0) { \
            printf("%s", tag); \
            printf(__VA_ARGS__); \
        } \
    } while(0)

// End of file.
