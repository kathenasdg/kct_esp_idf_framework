///
/// @file kct_storage_controllers_usb_unsupported.c
///
/// @brief Explicit USB Host errors on ESP chips without USB OTG support.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include "kct_storage_controllers_usb.h"

/// @brief Avoid pretending that a USB device connection is possible.
esp_err_t kct_storage_controllers_usb_get_default_configuration(
    kct_storage_controllers_usb_configuration *configuration)
{
    return configuration == NULL ? ESP_ERR_INVALID_ARG : ESP_ERR_NOT_SUPPORTED;
}

/// @brief Return a clear not-supported result, never fake an active host.
esp_err_t kct_storage_controllers_usb_initialize(
    kct_storage_controllers_usb *storage)
{
    return storage == NULL ? ESP_ERR_INVALID_ARG : ESP_ERR_NOT_SUPPORTED;
}

/// @brief Reject USB Host setup on a chip without the required peripheral.
esp_err_t kct_storage_controllers_usb_initialize_with_configuration(
    kct_storage_controllers_usb *storage,
    const kct_storage_controllers_usb_configuration *configuration)
{
    if(storage == NULL || configuration == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    return ESP_ERR_NOT_SUPPORTED;
}

/// @brief USB Host is permanently stopped on this target.
kct_storage_controllers_usb_status kct_storage_controllers_usb_get_status(
    kct_storage_controllers_usb *storage)
{
    if(storage != NULL) {
        return KCT_STORAGE_CONTROLLERS_USB_STOPPED;
    }

    return KCT_STORAGE_CONTROLLERS_USB_STOPPED;
}

/// @brief Report that USB Host is unsupported.
esp_err_t kct_storage_controllers_usb_get_last_error(
    kct_storage_controllers_usb *storage)
{
    if(storage == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    return ESP_ERR_NOT_SUPPORTED;
}

/// @brief An unsupported USB service can never become active.
kct_storage_controllers_usb_lifecycle
    kct_storage_controllers_usb_get_lifecycle(
        const kct_storage_controllers_usb *storage)
{
    if(storage != NULL) {
        return KCT_STORAGE_CONTROLLERS_USB_LIFECYCLE_STOPPED;
    }

    return KCT_STORAGE_CONTROLLERS_USB_LIFECYCLE_STOPPED;
}

/// @brief Distinguish unsupported hardware from a cleanup failure.
esp_err_t kct_storage_controllers_usb_get_cleanup_error(
    const kct_storage_controllers_usb *storage)
{
    return storage == NULL ? ESP_ERR_INVALID_ARG : ESP_ERR_NOT_SUPPORTED;
}

/// @brief Never return a mount point when no USB Host exists.
const char *kct_storage_controllers_usb_get_mount_point(
    kct_storage_controllers_usb *storage)
{
    if(storage != NULL) {
        return NULL;
    }

    return NULL;
}

/// @brief Reject USB writes without a USB Host peripheral.
esp_err_t kct_storage_controllers_usb_set(
    kct_storage_controllers_usb *storage,
    const char *filename,
    const char *contents)
{
    if(storage == NULL || filename == NULL || contents == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    return ESP_ERR_NOT_SUPPORTED;
}

/// @brief Reject USB reads without a USB Host peripheral.
esp_err_t kct_storage_controllers_usb_get(
    kct_storage_controllers_usb *storage,
    const char *filename,
    char *contents,
    size_t capacity)
{
    if(storage == NULL || filename == NULL || contents == NULL ||
        capacity == 0u) {
        return ESP_ERR_INVALID_ARG;
    }

    return ESP_ERR_NOT_SUPPORTED;
}

/// @brief Nothing was initialised or owned by the unsupported backend.
esp_err_t kct_storage_controllers_usb_deinitialize(
    kct_storage_controllers_usb *storage)
{
    return storage == NULL ? ESP_ERR_INVALID_ARG : ESP_ERR_NOT_SUPPORTED;
}

// End of file.
