///
/// @file esp_now.h
///
/// @brief ESP-NOW readiness query types for host regression tests.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once
// Peer counts are supplied by mocks so ESP-NOW reporting can be tested without
// establishing a connection.

#include "esp_err.h"

enum {
    ESP_ERR_ESPNOW_NOT_INIT = 0x4001
};

typedef struct {
    int total_num;
    int encrypt_num;
} esp_now_peer_num_t;

esp_err_t esp_now_get_peer_num(esp_now_peer_num_t *num);

// End of file.
