///
/// @file esp_bt.h
///
/// @brief Bluetooth controller status used by wireless host tests.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once
// Bluetooth controller states are selectable host responses, never evidence
// that radio services are active.

typedef enum {
    ESP_BT_CONTROLLER_STATUS_IDLE = 0,
    ESP_BT_CONTROLLER_STATUS_INITED,
    ESP_BT_CONTROLLER_STATUS_ENABLED
} esp_bt_controller_status_t;

esp_bt_controller_status_t esp_bt_controller_get_status(void);

// End of file.
