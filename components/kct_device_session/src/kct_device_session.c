///
/// @file kct_device_session.c
///
/// @brief Simple profile-based device lifetime with optional storage.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include "kct_device_session.h"
#include "kct_device_configuration.h"

/// @brief Configure only hardware selected by the framework's YAML profiles.
esp_err_t kct_device_session_initialize(kct_device_session *session,
    bool mount_sdcard)
{
    if(session == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if(session->display_ready || session->display_cleanup_needed ||
        session->storage_cleanup_needed) {
        return ESP_ERR_INVALID_STATE;
    }

    // Check shared peripheral pins before any hardware is started.
    // Missing SD wiring remains the storage driver's own error to report.
    kct_device_configuration_pin_conflict conflict = {0};
    kct_device_configuration_validation_status pin_result =
        kct_device_configuration_check_active_peripherals(
            kct_device_configuration_get_profiles(), mount_sdcard, false,
            false, &conflict);
    if(pin_result != KCT_DEVICE_CONFIGURATION_VALID) {
        session->last_error.operation =
            KCT_DEVICE_SESSION_OPERATION_DISPLAY_START;
        session->last_error.result = ESP_ERR_INVALID_ARG;
        return ESP_ERR_INVALID_ARG;
    }

    session->storage_result = ESP_ERR_NOT_SUPPORTED;
    session->last_error.operation =
        KCT_DEVICE_SESSION_OPERATION_DISPLAY_START;
    session->last_error.result = ESP_OK;

    esp_err_t result =
        kct_touch_display_controller_initialize_from_build_profile(
            &session->touch_display);

    // Successful startup is not the same as owning a resource. An I2C bus
    // may remain owned after a failed initialisation/cleanup attempt.
    session->display_cleanup_needed =
        session->touch_display.initialized ||
        session->touch_display.touch_i2c_device_registered ||
        session->touch_display.display_initialization_attempted ||
        session->touch_display.owned_touch_i2c_bus_handle != NULL;

    if(result != ESP_OK) {
        // Preserve the startup error; a later session shutdown can still
        // release any resources left by an unsuccessful cleanup.
        session->last_error.result = result;
        return result;
    }

    session->display_ready = true;

    if(mount_sdcard) {
        // A removable SD card is optional for this combined session.
        // Preserve its actual error code for the application to report,
        // but leave the working display and touch controllers available.
        session->storage_result =
            kct_storage_controllers_initialize(&session->storage);
        session->storage_ready = session->storage_result == ESP_OK;

        // A failed FAT mount can still leave an owned SPI host when its
        // cleanup also failed. Retain this independent cleanup flag so that
        // deinitialise() can retry without claiming the card is mounted.
        session->storage_cleanup_needed = session->storage.sdcard.mounted ||
            session->storage.sdcard.bus_owned;
        session->last_error.operation =
            KCT_DEVICE_SESSION_OPERATION_STORAGE_MOUNT;
        session->last_error.result = session->storage_result;
    }

    return ESP_OK;
}

/// @brief Keep touch reads behind a single, familiar get interface.
esp_err_t kct_device_session_get_touch_points(
    kct_device_session *session,
    kct_touch_controllers_point *points,
    size_t capacity,
    size_t *count)
{
    if(session == NULL || !session->display_ready) {
        return ESP_ERR_INVALID_STATE;
    }

    return kct_touch_display_controller_read_touch_points(
        &session->touch_display, points, capacity, count);
}

/// @brief Apply a colour to the complete active display geometry.
esp_err_t kct_device_session_set_background(
    kct_device_session *session,
    uint16_t rgb565_colour)
{
    if(session == NULL || !session->display_ready) {
        return ESP_ERR_INVALID_STATE;
    }

    uint16_t width = 0u;
    uint16_t height = 0u;
    esp_err_t result = kct_touch_display_controller_get_dimensions(
        &session->touch_display, &width, &height);

    if(result != ESP_OK) {
        return result;
    }

    if(width == 0u || height == 0u) {
        return ESP_ERR_INVALID_SIZE;
    }

    return kct_touch_display_controller_fill_rectangle(
        &session->touch_display, 0u, 0u, width - 1u, height - 1u,
        rgb565_colour);
}

/// @brief Read the current storage state without probing the SPI bus.
bool kct_device_session_get_storage_ready(
    const kct_device_session *session)
{
    return session != NULL && session->storage_ready;
}

/// @brief Copy the small stage/error report into application-owned memory.
esp_err_t kct_device_session_get_last_error(
    const kct_device_session *session,
    kct_device_session_error *error)
{
    if(session == NULL || error == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    *error = session->last_error;
    return ESP_OK;
}

/// @brief Unmount before deinitialising the display and touch controller.
esp_err_t kct_device_session_deinitialize(kct_device_session *session)
{
    if(session == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t result = ESP_OK;

    if(session->storage_cleanup_needed) {
        // Unmount storage before shutting down the display and touch.
        // Open storage streams prevent unmounting, so keep the session
        // alive if the application has forgotten to close one.
        result = kct_storage_controllers_deinitialize(&session->storage);
        session->last_error.operation =
            KCT_DEVICE_SESSION_OPERATION_STORAGE_UNMOUNT;
        session->last_error.result = result;

        if(result == ESP_OK) {
            session->storage_ready = false;
            session->storage_cleanup_needed = false;
        } else {
            // Retain ownership flags for a possible retry.
            return result;
        }
    }

    if(session->display_cleanup_needed) {
        // Cleanup is needed even when startup failed before display_ready.
        // Retain the flag if a touch device, GPIO or owned bus cannot be
        // released yet; the application can then retry deinitialisation.
        result = kct_touch_display_controller_deinitialize(
            &session->touch_display);
        session->last_error.operation =
            KCT_DEVICE_SESSION_OPERATION_DISPLAY_STOP;
        session->last_error.result = result;

        if(result == ESP_OK) {
            session->display_ready = false;
            session->display_cleanup_needed = false;
        }
    }

    return result;
}

// End of file.
