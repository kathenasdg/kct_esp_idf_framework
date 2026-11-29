///
/// @file usb_host.h
///
/// @brief Small USB Host library API surface used by the driver.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once
// USB host library events are synthetic so error and shutdown paths can run
// without a USB controller.

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"

typedef struct {
    bool skip_phy_setup;
    int intr_flags;
} usb_host_config_t;

enum {
    USB_HOST_LIB_EVENT_FLAGS_NO_CLIENTS = 1,
    USB_HOST_LIB_EVENT_FLAGS_ALL_FREE = 2
};

esp_err_t usb_host_install(const usb_host_config_t *config);
esp_err_t usb_host_uninstall(void);
esp_err_t usb_host_lib_handle_events(TickType_t ticks,
    uint32_t *flags);
esp_err_t usb_host_device_free_all(void);

// End of file.
