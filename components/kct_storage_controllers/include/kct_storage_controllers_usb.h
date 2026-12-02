///
/// @file kct_storage_controllers_usb.h
///
/// @brief Automatic USB OTG mass-storage detection and FAT file access.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdatomic.h>

#include "esp_err.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

/// @brief USB mass-storage driver types, kept opaque to application code.
/// @details The framework does not expose ESP-IDF USB implementation headers.
struct msc_host_device;
struct msc_host_vfs;

/// @brief Connection state of the single supported USB mass-storage drive.
typedef enum {
    KCT_STORAGE_CONTROLLERS_USB_STOPPED = 0,
    KCT_STORAGE_CONTROLLERS_USB_WAITING,
    KCT_STORAGE_CONTROLLERS_USB_MOUNTED,
    KCT_STORAGE_CONTROLLERS_USB_ERROR
} kct_storage_controllers_usb_status;

/// @brief Progress of the USB service, including unfinished shutdown.
typedef enum {
    KCT_STORAGE_CONTROLLERS_USB_LIFECYCLE_STOPPED = 0,
    KCT_STORAGE_CONTROLLERS_USB_LIFECYCLE_STARTING,
    KCT_STORAGE_CONTROLLERS_USB_LIFECYCLE_RUNNING,
    KCT_STORAGE_CONTROLLERS_USB_LIFECYCLE_STOPPING,
    KCT_STORAGE_CONTROLLERS_USB_LIFECYCLE_CLEANUP_RETRY
} kct_storage_controllers_usb_lifecycle;

/// @brief Settings for USB Host and filesystem registration.
/// @details The mount point is borrowed and must outlive the driver.
/// Powering the USB connector's 5 V VBUS rail is a hardware responsibility.
typedef struct {
    const char *mount_point; ///< Absolute VFS path, normally /usb.
    uint16_t worker_stack_size_bytes; ///< Worker task stack in bytes.
    uint8_t worker_priority; ///< FreeRTOS priority for USB handling.
    uint8_t maximum_open_files; ///< Maximum concurrent FAT file handles.
} kct_storage_controllers_usb_configuration;

/// @brief Caller-owned USB service with a single removable drive.
/// @details Initialise once. The worker detects and mounts a supported FAT
/// USB drive without application polling. All state and file access are
/// synchronised; no large transfer buffer is permanently retained here.
/// Do not copy this structure while the service is running.
typedef struct {
    const char *mount_point; ///< Borrowed VFS mount path.
    SemaphoreHandle_t lock; ///< Protects mounted volume and file operations.
    SemaphoreHandle_t unmounted; ///< Unmount completed before MSC stop.
    SemaphoreHandle_t stopped; ///< Worker shutdown notification.
    TaskHandle_t worker; ///< One FreeRTOS USB worker task.
    struct msc_host_device *device; ///< Owned USB MSC device handle.
    struct msc_host_vfs *vfs; ///< Owned filesystem registration.
    esp_err_t last_error; ///< Last detection, mount or unmount error.
    _Atomic unsigned int active_accesses; ///< Public calls using the mutex.
    _Atomic esp_err_t shutdown_error; ///< Latest shutdown-stage failure.
    /// @brief Readable shutdown progress; does not own resources.
    _Atomic kct_storage_controllers_usb_lifecycle lifecycle;
    _Atomic bool stop_requested; ///< Task-safe shutdown request.
    _Atomic bool class_uninstalled; ///< MSC class shutdown is complete.
    _Atomic bool shutdown_busy; ///< Only one task controls deinitialisation.
    bool unmount_acknowledged; ///< Shutdown passed the first worker stage.
    bool host_installed; ///< USB host still belongs to this instance.
    bool class_installed; ///< MSC class still belongs to this instance.
    uint8_t pending_address; ///< Address delivered by the MSC callback.
    uint8_t maximum_open_files; ///< FAT open-file allowance.
    bool connection_pending; ///< MSC discovery event was received.
    bool disconnection_pending; ///< Connected drive was removed.
    bool mounted; ///< VFS registration currently exists.
    bool initialized; ///< Host and worker have been started.
} kct_storage_controllers_usb;

/// @brief Fill configuration with safe, documented defaults.
/// @param configuration Caller-owned output; never allocated by the driver.
esp_err_t kct_storage_controllers_usb_get_default_configuration(
    kct_storage_controllers_usb_configuration *configuration);

/// @brief Start automatic detection and mounting of one USB flash drive.
/// @details A drive may be inserted before or after this call. Initialisation
/// starts the USB service and returns without waiting for a drive. Check
/// get_status() for MOUNTED before file I/O. The driver never formats media.
/// @warning USB host-capable hardware must provide a protected 5 V VBUS rail.
/// The native USB port cannot simultaneously serve as the USB serial console.
esp_err_t kct_storage_controllers_usb_initialize(
    kct_storage_controllers_usb *storage);

/// @brief Initialise with custom worker and filesystem settings.
esp_err_t kct_storage_controllers_usb_initialize_with_configuration(
    kct_storage_controllers_usb *storage,
    const kct_storage_controllers_usb_configuration *configuration);

/// @brief Report the current USB drive state without allocating memory.
kct_storage_controllers_usb_status kct_storage_controllers_usb_get_status(
    kct_storage_controllers_usb *storage);

/// @brief Return the last USB error (ESP_OK if no error has occurred).
esp_err_t kct_storage_controllers_usb_get_last_error(
    kct_storage_controllers_usb *storage);

/// @brief Read shutdown progress without touching a deleted mutex.
kct_storage_controllers_usb_lifecycle
    kct_storage_controllers_usb_get_lifecycle(
        const kct_storage_controllers_usb *storage);

/// @brief Return the most recent cleanup failure, or ESP_OK.
esp_err_t kct_storage_controllers_usb_get_cleanup_error(
    const kct_storage_controllers_usb *storage);

/// @brief Return the borrowed mount path while a drive is available.
/// @return The configured path or NULL if no drive is mounted.
const char *kct_storage_controllers_usb_get_mount_point(
    kct_storage_controllers_usb *storage);

/// @brief Write up to 64 KiB of text on the mounted USB drive.
/// @details Oversized text cannot replace an existing file. Accepts one
/// filename only, such as hello.txt, without slashes.
/// Files are closed and flushed before this function returns.
esp_err_t kct_storage_controllers_usb_set(
    kct_storage_controllers_usb *storage,
    const char *filename,
    const char *contents);

/// @brief Read up to 64 KiB of text into a caller-owned buffer.
/// @details Returns ESP_ERR_INVALID_SIZE rather than truncating a file.
esp_err_t kct_storage_controllers_usb_get(
    kct_storage_controllers_usb *storage,
    const char *filename,
    char *contents,
    size_t capacity);

/// @brief Unmount the drive and release the USB stack and worker resources.
/// @details Close application-owned files first and do not unplug a drive
/// during an active write. Shutdown blocks new operations and waits for
/// current operations to finish. If cleanup fails or times out, call again
/// on the SAME structure: ownership and completed stages remain recorded.
/// Do not copy, free or reinitialise the object until shutdown succeeds.
esp_err_t kct_storage_controllers_usb_deinitialize(
    kct_storage_controllers_usb *storage);

// End of file.
