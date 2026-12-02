///
/// @file kct_storage_controllers_usb.c
///
/// @brief USB Host MSC detection, automatic FAT mount and bounded text I/O.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

// ESP-IDF 6.1 FAT headers depend on bool being defined before inclusion.
// Include the standard type explicitly rather than relying on other headers.
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>

#include "esp_vfs_fat.h"
#include "usb/usb_host.h"
#include "usb/msc_host_vfs.h"

#include "kct_storage_controllers_usb.h"
#include "kct_storage_controllers_transfer_limits.h"

/// @brief Avoid large persistent buffers on small microcontrollers.
enum {
    KCT_USB_PATH_CAPACITY = 160,
    KCT_USB_WORKER_STACK = 4096,
    KCT_USB_WORKER_PRIORITY = 5,
    KCT_USB_MAX_OPEN_FILES = 3,
    KCT_USB_SHUTDOWN_MILLISECONDS = 10000,
    KCT_USB_EVENT_WAIT_MILLISECONDS = 10,
    KCT_USB_SHUTDOWN_ATTEMPTS = 100,
    KCT_USB_RETRY_PAUSE_MILLISECONDS = 250
};

/// @brief The default mount point remains valid for the whole application.
static const char kct_usb_default_mount_point[] = "/usb";

/// @brief Accept only a safe single-component filename.
static bool kct_usb_filename_is_valid(const char *filename)
{
    if(filename == NULL || filename[0] == '\0' || filename[0] == '.') {
        return false;
    }

    for(size_t index = 0u; filename[index] != '\0'; index++) {
        char character = filename[index];

        if(!((character >= 'a' && character <= 'z') ||
            (character >= 'A' && character <= 'Z') ||
            (character >= '0' && character <= '9') ||
            character == '_' || character == '-' || character == '.')) {
            return false;
        }
    }

    return true;
}

/// @brief Construct a bounded absolute path without heap allocation.
static esp_err_t kct_usb_make_path(
    const kct_storage_controllers_usb *storage,
    const char *filename,
    char *path)
{
    if(!kct_usb_filename_is_valid(filename)) {
        return ESP_ERR_INVALID_ARG;
    }

    // Include '/' and the final NUL in the length calculation.
    size_t length = strlen(storage->mount_point) + strlen(filename) + 2u;

    if(length > KCT_USB_PATH_CAPACITY) {
        return ESP_ERR_INVALID_SIZE;
    }

    int written = snprintf(path, KCT_USB_PATH_CAPACITY, "%s/%s",
        storage->mount_point, filename);

    if(written < 0) {
        return ESP_FAIL;
    }

    return ESP_OK;
}

/// @brief Keep the worker mutex alive until every admitted call completes.
/// @details A call may race with the first shutdown request. Count it before
/// touching any other field, and recheck the stop flag afterwards. Calls
/// arriving after shutdown only inspect atomics, even after mutex deletion.
static bool kct_usb_begin_access(kct_storage_controllers_usb *storage)
{
    if(storage == NULL || atomic_load(&storage->stop_requested)) {
        return false;
    }

    atomic_fetch_add(&storage->active_accesses, 1u);

    if(atomic_load(&storage->stop_requested)) {
        atomic_fetch_sub(&storage->active_accesses, 1u);
        return false;
    }

    if(!storage->initialized || storage->lock == NULL) {
        atomic_fetch_sub(&storage->active_accesses, 1u);
        return false;
    }

    return true;
}

/// @brief Release the access reservation after the mutex is no longer used.
static void kct_usb_end_access(kct_storage_controllers_usb *storage)
{
    atomic_fetch_sub(&storage->active_accesses, 1u);
}

/// @brief Drop only framework-owned synchronisation after complete teardown.
/// @details Do not memset the atomic stop flag. A late public call must be
/// rejected before trying to use a semaphore that no longer exists.
static void kct_usb_finish_shutdown(kct_storage_controllers_usb *storage)
{
    vSemaphoreDelete(storage->stopped);
    vSemaphoreDelete(storage->unmounted);
    vSemaphoreDelete(storage->lock);

    storage->stopped = NULL;
    storage->unmounted = NULL;
    storage->lock = NULL;
    storage->worker = NULL;
    storage->device = NULL;
    storage->vfs = NULL;
    storage->mount_point = NULL;
    storage->maximum_open_files = 0u;
    storage->mounted = false;
    storage->initialized = false;
    atomic_store(&storage->lifecycle,
        KCT_STORAGE_CONTROLLERS_USB_LIFECYCLE_STOPPED);
    storage->connection_pending = false;
    storage->disconnection_pending = false;
    storage->unmount_acknowledged = false;
    storage->last_error = ESP_OK;
    atomic_store(&storage->shutdown_error, ESP_OK);
    // Keep stop_requested true until the next explicit initialisation.
}

/// @brief Roll back startup when no worker was created successfully.
/// @details Failed ESP-IDF uninstalls retain their ownership flags so the
/// caller can retry using deinitialize() rather than losing the resources.
static esp_err_t kct_usb_release_unstarted(kct_storage_controllers_usb *storage)
{
    if(storage->class_installed) {
        esp_err_t result = msc_host_uninstall();
        if(result != ESP_OK) {
            return result;
        }
        storage->class_installed = false;
    }

    if(storage->host_installed) {
        esp_err_t result = usb_host_uninstall();
        if(result != ESP_OK) {
            return result;
        }
        storage->host_installed = false;
    }

    return ESP_OK;
}

/// @brief An MSC callback records events without mounting inside a callback.
/// @details The callback runs in the same worker that handles MSC events.
/// Its void argument is mandatory in the ESP-IDF callback interface.
static void kct_usb_msc_event(
    const msc_host_event_t *event,
    void *argument)
{
    kct_storage_controllers_usb *storage = argument;

    if(storage == NULL || event == NULL) {
        return;
    }

    if(event->event == MSC_DEVICE_CONNECTED) {
        storage->pending_address = event->device.address;
        storage->connection_pending = true;
    } else if(event->event == MSC_DEVICE_DISCONNECTED &&
        event->device.handle == storage->device) {
        storage->disconnection_pending = true;
    }
}

/// @brief Unregister the volume before releasing the MSC device handle.
/// @details The caller already owns the lock. Keep handles on failure so a
/// subsequent cleanup attempt cannot free an active filesystem by mistake.
static esp_err_t kct_usb_unmount_locked(
    kct_storage_controllers_usb *storage)
{
    if(storage->vfs != NULL) {
        esp_err_t result = msc_host_vfs_unregister(storage->vfs);

        if(result != ESP_OK) {
            return result;
        }

        storage->vfs = NULL;
        storage->mounted = false;
    }

    if(storage->device != NULL) {
        esp_err_t result = msc_host_uninstall_device(storage->device);

        if(result != ESP_OK) {
            return result;
        }

        storage->device = NULL;
    }

    return ESP_OK;
}

/// @brief Install and mount a newly detected mass-storage device.
/// @details A failed mount never attempts to format the attached drive.
static esp_err_t kct_usb_mount_locked(
    kct_storage_controllers_usb *storage,
    uint8_t address)
{
    esp_err_t result = msc_host_install_device(address, &storage->device);

    if(result != ESP_OK) {
        storage->device = NULL;
        return result;
    }

    esp_vfs_fat_mount_config_t config = {
        .format_if_mount_failed = false,
        .max_files = storage->maximum_open_files,
        .allocation_unit_size = 0
    };

    result = msc_host_vfs_register(storage->device,
        storage->mount_point, &config, &storage->vfs);

    if(result != ESP_OK) {
        storage->vfs = NULL;
        esp_err_t release = msc_host_uninstall_device(storage->device);

        if(release == ESP_OK) {
            storage->device = NULL;
        }

        return result;
    }

    storage->mounted = true;
    storage->last_error = ESP_OK;

    return ESP_OK;
}

/// @brief Service USB host and MSC events with one small background task.
/// @details The library and class-driver event pumps must both run. Keeping
/// them on the same worker saves a second framework-managed task stack.
static void kct_usb_worker(void *argument)
{
    kct_storage_controllers_usb *storage = argument;

    while(!atomic_load(&storage->stop_requested)) {
        uint32_t flags = 0u;

        usb_host_lib_handle_events(pdMS_TO_TICKS(KCT_USB_EVENT_WAIT_MILLISECONDS),
            &flags);
        msc_host_handle_events(pdMS_TO_TICKS(KCT_USB_EVENT_WAIT_MILLISECONDS));

        // All mounting and unmounting is serialised against file operations.
        if(xSemaphoreTake(storage->lock, portMAX_DELAY) == pdTRUE) {
            if(storage->disconnection_pending) {
                storage->disconnection_pending = false;
                storage->last_error = kct_usb_unmount_locked(storage);
            }

            if(storage->connection_pending) {
                uint8_t address = storage->pending_address;
                storage->connection_pending = false;

                // Only one USB disk can be mounted by this instance.
                if(storage->device == NULL) {
                    storage->last_error = kct_usb_mount_locked(
                        storage, address);
                }
            }

            xSemaphoreGive(storage->lock);
        }
    }

    // Keep the worker alive if FAT unregistration or device release fails.
    // The caller can time out and retry deinitialisation without losing any
    // owned handle. Never uninstall MSC while a device or VFS is still owned.
    unsigned int release_failures = 0u;
    while(true) {
        esp_err_t result = ESP_ERR_TIMEOUT;

        if(xSemaphoreTake(storage->lock, portMAX_DELAY) == pdTRUE) {
            result = kct_usb_unmount_locked(storage);
            atomic_store(&storage->shutdown_error, result);
            if(result != ESP_OK) {
                atomic_store(&storage->lifecycle,
                    KCT_STORAGE_CONTROLLERS_USB_LIFECYCLE_CLEANUP_RETRY);
            }
            xSemaphoreGive(storage->lock);
        }

        if(result == ESP_OK) {
            break;
        }
        release_failures++;
        if(release_failures >= KCT_USB_SHUTDOWN_ATTEMPTS) {
            // Slow down persistent failures, but never discard ownership.
            release_failures = 0u;
            vTaskDelay(pdMS_TO_TICKS(KCT_USB_RETRY_PAUSE_MILLISECONDS));
        }

        uint32_t flags = 0u;
        usb_host_lib_handle_events(pdMS_TO_TICKS(KCT_USB_EVENT_WAIT_MILLISECONDS),
            &flags);
        msc_host_handle_events(pdMS_TO_TICKS(KCT_USB_EVENT_WAIT_MILLISECONDS));
    }

    // Signal this stage exactly once. The requesting task consumes the
    // semaphore once and remembers the stage, even if a later wait times out.
    atomic_store(&storage->lifecycle,
        KCT_STORAGE_CONTROLLERS_USB_LIFECYCLE_STOPPING);
    xSemaphoreGive(storage->unmounted);

    // MSC uninstall must be called from another task. Keep pumping its
    // events while that task tries or retries the class-driver teardown.
    while(!atomic_load(&storage->class_uninstalled)) {
        uint32_t flags = 0u;
        usb_host_lib_handle_events(pdMS_TO_TICKS(KCT_USB_EVENT_WAIT_MILLISECONDS),
            &flags);
        msc_host_handle_events(pdMS_TO_TICKS(KCT_USB_EVENT_WAIT_MILLISECONDS));
    }

    // The USB Host library may temporarily refuse uninstall while devices
    // are being freed. Never report worker completion until it succeeds.
    while(storage->host_installed) {
        for(int attempt = 0; attempt < KCT_USB_SHUTDOWN_ATTEMPTS; attempt++) {
            uint32_t flags = 0u;
            usb_host_lib_handle_events(pdMS_TO_TICKS(KCT_USB_EVENT_WAIT_MILLISECONDS),
                &flags);

            if((flags & USB_HOST_LIB_EVENT_FLAGS_NO_CLIENTS) != 0u) {
                usb_host_device_free_all();
            }

            if((flags & USB_HOST_LIB_EVENT_FLAGS_ALL_FREE) != 0u) {
                break;
            }
        }

        esp_err_t result = usb_host_uninstall();
        atomic_store(&storage->shutdown_error, result);
        if(result != ESP_OK) {
            atomic_store(&storage->lifecycle,
                KCT_STORAGE_CONTROLLERS_USB_LIFECYCLE_CLEANUP_RETRY);
        }

        if(result == ESP_OK) {
            storage->host_installed = false;
            atomic_store(&storage->lifecycle,
                KCT_STORAGE_CONTROLLERS_USB_LIFECYCLE_STOPPING);
        } else {
            vTaskDelay(pdMS_TO_TICKS(KCT_USB_EVENT_WAIT_MILLISECONDS));
        }
    }

    // Nothing accesses the storage after signalling final completion.
    xSemaphoreGive(storage->stopped);
    vTaskDelete(NULL);
}

/// @brief Return default configuration without allocating memory.
esp_err_t kct_storage_controllers_usb_get_default_configuration(
    kct_storage_controllers_usb_configuration *configuration)
{
    if(configuration == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    configuration->mount_point = kct_usb_default_mount_point;
    configuration->worker_stack_size_bytes = KCT_USB_WORKER_STACK;
    configuration->worker_priority = KCT_USB_WORKER_PRIORITY;
    configuration->maximum_open_files = KCT_USB_MAX_OPEN_FILES;

    return ESP_OK;
}

/// @brief Start native USB Host and MSC services without waiting for media.
esp_err_t kct_storage_controllers_usb_initialize(
    kct_storage_controllers_usb *storage)
{
    kct_storage_controllers_usb_configuration configuration = {0};

    esp_err_t result =
        kct_storage_controllers_usb_get_default_configuration(
            &configuration);

    if(result != ESP_OK) {
        return result;
    }

    return kct_storage_controllers_usb_initialize_with_configuration(
        storage, &configuration);
}

/// @brief Start the USB worker and release partial resources on any failure.
esp_err_t kct_storage_controllers_usb_initialize_with_configuration(
    kct_storage_controllers_usb *storage,
    const kct_storage_controllers_usb_configuration *configuration)
{
    if(storage == NULL || configuration == NULL ||
        configuration->mount_point == NULL ||
        configuration->mount_point[0] != '/' ||
        configuration->mount_point[1] == '\0' ||
        configuration->worker_stack_size_bytes < 3072u ||
        configuration->worker_priority == 0u ||
        configuration->maximum_open_files == 0u) {
        return ESP_ERR_INVALID_ARG;
    }

    size_t path_length = strlen(configuration->mount_point);

    if(path_length > KCT_USB_PATH_CAPACITY - 16u ||
        configuration->mount_point[path_length - 1u] == '/') {
        return ESP_ERR_INVALID_ARG;
    }

    if(storage->initialized || storage->host_installed ||
        storage->class_installed || storage->lock != NULL ||
        storage->worker != NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    // No caller may access an instance while it is being initialised.
    atomic_store(&storage->stop_requested, true);
    atomic_store(&storage->active_accesses, 0u);
    atomic_store(&storage->shutdown_busy, false);
    storage->host_installed = false;
    storage->class_installed = false;
    storage->unmount_acknowledged = false;
    atomic_store(&storage->shutdown_error, ESP_OK);
    atomic_store(&storage->lifecycle,
        KCT_STORAGE_CONTROLLERS_USB_LIFECYCLE_STARTING);
    storage->worker = NULL;
    storage->device = NULL;
    storage->vfs = NULL;
    storage->mounted = false;
    storage->connection_pending = false;
    storage->disconnection_pending = false;

    storage->lock = xSemaphoreCreateMutex();
    storage->unmounted = xSemaphoreCreateBinary();
    storage->stopped = xSemaphoreCreateBinary();

    if(storage->lock == NULL || storage->unmounted == NULL ||
        storage->stopped == NULL) {
        if(storage->lock != NULL) {
            vSemaphoreDelete(storage->lock);
        }

        if(storage->unmounted != NULL) {
            vSemaphoreDelete(storage->unmounted);
        }

        if(storage->stopped != NULL) {
            vSemaphoreDelete(storage->stopped);
        }

        storage->lock = NULL;
        storage->unmounted = NULL;
        storage->stopped = NULL;
        return ESP_ERR_NO_MEM;
    }

    storage->mount_point = configuration->mount_point;
    storage->maximum_open_files = configuration->maximum_open_files;
    storage->last_error = ESP_OK;
    atomic_store(&storage->class_uninstalled, false);

    usb_host_config_t host_config = {
        .skip_phy_setup = false,
        .intr_flags = 0
    };

    esp_err_t result = usb_host_install(&host_config);

    if(result != ESP_OK) {
        goto failed;
    }
    storage->host_installed = true;

    msc_host_driver_config_t msc_config = {
        .create_backround_task = false,
        .task_priority = configuration->worker_priority,
        .stack_size = configuration->worker_stack_size_bytes,
        .core_id = tskNO_AFFINITY,
        .callback = kct_usb_msc_event,
        .callback_arg = storage
    };

    result = msc_host_install(&msc_config);
    if(result != ESP_OK) {
        goto failed;
    }

    storage->class_installed = true;
    // The scheduler may run the worker before xTaskCreate returns.
    // Clear the stop flag first so the worker cannot exit during startup.
    atomic_store(&storage->stop_requested, false);
    BaseType_t created = xTaskCreate(kct_usb_worker, "kct_usb_host",
        configuration->worker_stack_size_bytes, storage,
        configuration->worker_priority, &storage->worker);

    if(created != pdPASS) {
        atomic_store(&storage->stop_requested, true);
        storage->worker = NULL;
        result = ESP_ERR_NO_MEM;
        goto failed;
    }

    storage->initialized = true;
    atomic_store(&storage->lifecycle,
        KCT_STORAGE_CONTROLLERS_USB_LIFECYCLE_RUNNING);
    atomic_store(&storage->stop_requested, false);

    return ESP_OK;

failed:
    ; // A C label must precede a statement before local declarations.
    // Preserve ownership and the semaphores if rollback itself fails.
    // Deinitialisation then has a safe path to retry the remaining steps.
    esp_err_t release = kct_usb_release_unstarted(storage);
    if(release != ESP_OK) {
        storage->initialized = true;
        atomic_store(&storage->shutdown_error, release);
        atomic_store(&storage->lifecycle,
            KCT_STORAGE_CONTROLLERS_USB_LIFECYCLE_CLEANUP_RETRY);
        return release;
    }

    kct_usb_finish_shutdown(storage);

    return result;
}

/// @brief Safely obtain the current mount state from another task.
kct_storage_controllers_usb_status kct_storage_controllers_usb_get_status(
    kct_storage_controllers_usb *storage)
{
    if(!kct_usb_begin_access(storage)) {
        return KCT_STORAGE_CONTROLLERS_USB_STOPPED;
    }

    xSemaphoreTake(storage->lock, portMAX_DELAY);
    kct_storage_controllers_usb_status status =
        KCT_STORAGE_CONTROLLERS_USB_WAITING;

    if(storage->mounted) {
        status = KCT_STORAGE_CONTROLLERS_USB_MOUNTED;
    } else if(storage->last_error != ESP_OK) {
        status = KCT_STORAGE_CONTROLLERS_USB_ERROR;
    }

    xSemaphoreGive(storage->lock);
    kct_usb_end_access(storage);

    return status;
}

/// @brief Return a recent mount or USB transport error.
esp_err_t kct_storage_controllers_usb_get_last_error(
    kct_storage_controllers_usb *storage)
{
    if(!kct_usb_begin_access(storage)) {
        return ESP_ERR_INVALID_STATE;
    }

    xSemaphoreTake(storage->lock, portMAX_DELAY);
    esp_err_t result = storage->last_error;
    xSemaphoreGive(storage->lock);
    kct_usb_end_access(storage);

    return result;
}

/// @brief Report lifecycle state without using a semaphore.
kct_storage_controllers_usb_lifecycle
    kct_storage_controllers_usb_get_lifecycle(
        const kct_storage_controllers_usb *storage)
{
    return storage == NULL ?
        KCT_STORAGE_CONTROLLERS_USB_LIFECYCLE_STOPPED :
        atomic_load(&storage->lifecycle);
}

/// @brief Report cleanup errors even when normal I/O is blocked.
esp_err_t kct_storage_controllers_usb_get_cleanup_error(
    const kct_storage_controllers_usb *storage)
{
    return storage == NULL ? ESP_ERR_INVALID_ARG :
        atomic_load(&storage->shutdown_error);
}

/// @brief Borrow the configured mount path only while FAT is available.
const char *kct_storage_controllers_usb_get_mount_point(
    kct_storage_controllers_usb *storage)
{
    if(!kct_usb_begin_access(storage)) {
        return NULL;
    }

    xSemaphoreTake(storage->lock, portMAX_DELAY);
    const char *path = storage->mounted ? storage->mount_point : NULL;
    xSemaphoreGive(storage->lock);
    kct_usb_end_access(storage);

    return path;
}

/// @brief Write one text file while preventing concurrent drive removal.
esp_err_t kct_storage_controllers_usb_set(
    kct_storage_controllers_usb *storage,
    const char *filename,
    const char *contents)
{
    if(storage == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    // Check before fopen() so an oversized value cannot truncate a file.
    size_t length = 0u;
    esp_err_t result = kct_storage_controllers_check_text_size(
        contents, &length);
    if(result != ESP_OK) {
        return result;
    }

    if(!kct_usb_begin_access(storage)) {
        return ESP_ERR_INVALID_STATE;
    }

    xSemaphoreTake(storage->lock, portMAX_DELAY);
    if(!storage->mounted) {
        xSemaphoreGive(storage->lock);
        kct_usb_end_access(storage);
        return ESP_ERR_INVALID_STATE;
    }

    char path[KCT_USB_PATH_CAPACITY] = {0};
    result = kct_usb_make_path(storage, filename, path);

    if(result == ESP_OK) {
        FILE *file = fopen(path, "wb");

        if(file == NULL) {
            result = ESP_FAIL;
        } else {
            if(fwrite(contents, 1u, length, file) != length ||
                fflush(file) != 0) {
                result = ESP_FAIL;
            }

            if(fclose(file) != 0) {
                result = ESP_FAIL;
            }
        }
    }

    xSemaphoreGive(storage->lock);
    kct_usb_end_access(storage);

    return result;
}

/// @brief Read a complete text file without silent truncation.
esp_err_t kct_storage_controllers_usb_get(
    kct_storage_controllers_usb *storage,
    const char *filename,
    char *contents,
    size_t capacity)
{
    if(storage == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t size_result = kct_storage_controllers_check_text_capacity(
        contents, capacity);
    if(size_result != ESP_OK) {
        return size_result;
    }

    if(!kct_usb_begin_access(storage)) {
        return ESP_ERR_INVALID_STATE;
    }

    xSemaphoreTake(storage->lock, portMAX_DELAY);
    if(!storage->mounted) {
        xSemaphoreGive(storage->lock);
        kct_usb_end_access(storage);
        return ESP_ERR_INVALID_STATE;
    }

    char path[KCT_USB_PATH_CAPACITY] = {0};
    esp_err_t result = kct_usb_make_path(storage, filename, path);

    if(result == ESP_OK) {
        FILE *file = fopen(path, "rb");

        if(file == NULL) {
            result = ESP_ERR_NOT_FOUND;
        } else {
            size_t bytes = fread(contents, 1u, capacity - 1u, file);

            if(ferror(file)) {
                result = ESP_FAIL;
            } else if(bytes == capacity - 1u) {
                int extra = fgetc(file);

                if(extra != EOF) {
                    result = ESP_ERR_INVALID_SIZE;
                } else if(ferror(file)) {
                    result = ESP_FAIL;
                }
            }

            if(result == ESP_OK) {
                contents[bytes] = '\0';
            } else {
                contents[0] = '\0';
            }

            if(fclose(file) != 0 && result == ESP_OK) {
                result = ESP_FAIL;
            }
        }
    }

    xSemaphoreGive(storage->lock);
    kct_usb_end_access(storage);

    return result;
}

/// @brief Complete USB teardown in retryable stages, without lost handles.
esp_err_t kct_storage_controllers_usb_deinitialize(
    kct_storage_controllers_usb *storage)
{
    if(storage == NULL || atomic_exchange(&storage->shutdown_busy, true)) {
        return ESP_ERR_INVALID_STATE;
    }

    if(!storage->initialized || storage->stopped == NULL) {
        atomic_store(&storage->shutdown_busy, false);
        return ESP_ERR_INVALID_STATE;
    }

    // Gate all new public calls before waiting for already admitted callers.
    // They must release the mutex before the worker can unmount the volume.
    atomic_store(&storage->stop_requested, true);
    atomic_store(&storage->lifecycle,
        KCT_STORAGE_CONTROLLERS_USB_LIFECYCLE_STOPPING);

    for(int attempt = 0;
        attempt < KCT_USB_SHUTDOWN_MILLISECONDS /
            KCT_USB_EVENT_WAIT_MILLISECONDS; attempt++) {
        if(atomic_load(&storage->active_accesses) == 0u) {
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(KCT_USB_EVENT_WAIT_MILLISECONDS));
    }

    if(atomic_load(&storage->active_accesses) != 0u) {
        atomic_store(&storage->shutdown_error, ESP_ERR_TIMEOUT);
        atomic_store(&storage->lifecycle,
            KCT_STORAGE_CONTROLLERS_USB_LIFECYCLE_CLEANUP_RETRY);
        atomic_store(&storage->shutdown_busy, false);
        return ESP_ERR_TIMEOUT;
    }

    // Failed startup has no worker. Only release what installation actually
    // succeeded in acquiring; retain ownership on a failed uninstall.
    if(storage->worker == NULL) {
        esp_err_t result = kct_usb_release_unstarted(storage);
        if(result == ESP_OK) {
            kct_usb_finish_shutdown(storage);
        } else {
            atomic_store(&storage->shutdown_error, result);
            atomic_store(&storage->lifecycle,
                KCT_STORAGE_CONTROLLERS_USB_LIFECYCLE_CLEANUP_RETRY);
        }
        atomic_store(&storage->shutdown_busy, false);
        return result;
    }

    // This semaphore is consumed only once. A later retry skips the stage,
    // even if the next class/worker wait timed out the previous time.
    if(!storage->unmount_acknowledged) {
        if(xSemaphoreTake(storage->unmounted,
            pdMS_TO_TICKS(KCT_USB_SHUTDOWN_MILLISECONDS)) != pdTRUE) {
            atomic_store(&storage->lifecycle,
                KCT_STORAGE_CONTROLLERS_USB_LIFECYCLE_CLEANUP_RETRY);
            atomic_store(&storage->shutdown_busy, false);
            return atomic_load(&storage->shutdown_error) == ESP_OK ?
                ESP_ERR_TIMEOUT : atomic_load(&storage->shutdown_error);
        }
        storage->unmount_acknowledged = true;
    }

    // The worker pumps MSC events until this uninstall is acknowledged.
    if(!atomic_load(&storage->class_uninstalled)) {
        esp_err_t result = msc_host_uninstall();
        if(result != ESP_OK) {
            atomic_store(&storage->shutdown_error, result);
            atomic_store(&storage->lifecycle,
                KCT_STORAGE_CONTROLLERS_USB_LIFECYCLE_CLEANUP_RETRY);
            atomic_store(&storage->shutdown_busy, false);
            return result;
        }
        storage->class_installed = false;
        atomic_store(&storage->class_uninstalled, true);
    }

    // The worker only signals stopped after usb_host_uninstall succeeds.
    // A timeout here leaves all semaphores and shutdown stages intact.
    if(xSemaphoreTake(storage->stopped,
        pdMS_TO_TICKS(KCT_USB_SHUTDOWN_MILLISECONDS)) != pdTRUE) {
        atomic_store(&storage->shutdown_busy, false);
        return atomic_load(&storage->shutdown_error) == ESP_OK ?
            ESP_ERR_TIMEOUT : atomic_load(&storage->shutdown_error);
    }

    kct_usb_finish_shutdown(storage);
    atomic_store(&storage->shutdown_busy, false);

    return ESP_OK;
}

// End of file.
