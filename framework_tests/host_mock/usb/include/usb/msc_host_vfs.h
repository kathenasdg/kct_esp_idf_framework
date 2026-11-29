///
/// @file msc_host_vfs.h
///
/// @brief Minimal MSC host and VFS declarations for host regressions.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once
// MSC handles and VFS calls are faked to exercise device arrival, mount and
// disconnect paths.

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include "esp_err.h"
#include "esp_vfs_fat.h"
#include "freertos/FreeRTOS.h"

struct msc_host_device;
struct msc_host_vfs;

typedef struct msc_host_device *msc_host_device_handle_t;
typedef struct msc_host_vfs *msc_host_vfs_handle_t;

typedef struct {
    enum { MSC_DEVICE_CONNECTED, MSC_DEVICE_DISCONNECTED } event;
    union {
        uint8_t address;
        msc_host_device_handle_t handle;
    } device;
} msc_host_event_t;

typedef void (*msc_host_event_cb_t)(const msc_host_event_t *event,
    void *argument);

typedef struct {
    bool create_backround_task;
    size_t task_priority;
    size_t stack_size;
    BaseType_t core_id;
    msc_host_event_cb_t callback;
    void *callback_arg;
} msc_host_driver_config_t;

esp_err_t msc_host_install(const msc_host_driver_config_t *config);
esp_err_t msc_host_uninstall(void);
esp_err_t msc_host_install_device(uint8_t address,
    msc_host_device_handle_t *device);
esp_err_t msc_host_uninstall_device(msc_host_device_handle_t device);
esp_err_t msc_host_vfs_register(msc_host_device_handle_t device,
    const char *mount_point, const esp_vfs_fat_mount_config_t *config,
    msc_host_vfs_handle_t *vfs);
esp_err_t msc_host_vfs_unregister(msc_host_vfs_handle_t vfs);
esp_err_t msc_host_handle_events(TickType_t ticks);

// End of file.
