///
/// @file test_storage_usb.c
///
/// @brief Exercise the real USB backend against a deterministic MSC mock.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

// Run the USB mass-storage lifecycle with mocked events and real host worker
// threads. Synchronisation and ownership assertions catch races and missing
// cleanup.
// USB events, FreeRTOS synchronisation and VFS registration are mocked,
// but host pthreads run the actual storage worker. Atomic fault switches
// exercise repeated cleanup and concurrent public status reads safely.

#include <assert.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "usb/usb_host.h"
#include "usb/msc_host_vfs.h"
#include "kct_storage_controllers_usb.h"
#include "kct_storage_controllers_transfer_limits.h"

/// @brief The host filesystem acts as a fake FAT volume inside a temp dir.
struct msc_host_device { int identity; };
struct msc_host_vfs { int identity; };
struct mock_task { pthread_t thread; };

/// @brief Track both mutex and binary semaphore behaviour.
struct mock_semaphore {
    pthread_mutex_t mutex;
    pthread_cond_t condition;
    bool is_binary;
    int count;
};

static struct msc_host_device fake_device = {1};
static struct msc_host_vfs fake_vfs = {1};
static struct mock_task fake_task;
static msc_host_event_cb_t event_callback = NULL;
static void *callback_argument = NULL;
static atomic_int pending_event;
static atomic_bool refuse_mount;
static atomic_int unmount_count;
// Unmount failures are deliberately transient to test safe retry.
static atomic_int unmount_failures;
static atomic_int device_uninstall_failures;
// Atomic counters are shared with the USB host worker thread.
static atomic_int mount_count;
static atomic_bool class_stop_requested;
static atomic_bool class_stop_acknowledged;
static atomic_int class_uninstall_failures;
static atomic_int host_uninstall_failures;
static atomic_int host_uninstall_attempts;
static atomic_bool polling_active;

/// @brief Construct a host semaphore with no permanent hardware resources.
/// @details The binary variant starts unavailable; the mutex variant starts
/// unlocked.
static SemaphoreHandle_t mock_create_semaphore(bool binary)
{
    SemaphoreHandle_t semaphore = calloc(1u, sizeof(*semaphore));
    assert(semaphore != NULL);
    assert(pthread_mutex_init(&semaphore->mutex, NULL) == 0);
    assert(pthread_cond_init(&semaphore->condition, NULL) == 0);
    semaphore->is_binary = binary;
    semaphore->count = binary ? 0 : 1;
    return semaphore;
}

/// @details Create a signalled semaphore so a FreeRTOS-style mutex can be taken
/// immediately.
SemaphoreHandle_t xSemaphoreCreateMutex(void)
{
    return mock_create_semaphore(false);
}

/// @details Create an unsignalled semaphore for a worker completion handshake.
SemaphoreHandle_t xSemaphoreCreateBinary(void)
{
    return mock_create_semaphore(true);
}

/// @details Support nonblocking, indefinite and bounded waits using a real
/// pthread condition.
BaseType_t xSemaphoreTake(SemaphoreHandle_t semaphore, TickType_t ticks)
{
    assert(semaphore != NULL);
    pthread_mutex_lock(&semaphore->mutex);

    while(semaphore->count == 0) {
        if(ticks == 0u) {
            pthread_mutex_unlock(&semaphore->mutex);
            return pdFALSE;
        }

        if(ticks == portMAX_DELAY) {
            pthread_cond_wait(&semaphore->condition, &semaphore->mutex);
            continue;
        }

        struct timespec until = {0};
        clock_gettime(CLOCK_REALTIME, &until);
        until.tv_sec += 2;

        int result = pthread_cond_timedwait(&semaphore->condition,
            &semaphore->mutex, &until);

        if(result != 0) {
            pthread_mutex_unlock(&semaphore->mutex);
            return pdFALSE;
        }
    }

    semaphore->count = 0;
    pthread_mutex_unlock(&semaphore->mutex);
    return pdTRUE;
}

/// @details Wake waiters on a worker acknowledgement or released mutex.
BaseType_t xSemaphoreGive(SemaphoreHandle_t semaphore)
{
    assert(semaphore != NULL);
    pthread_mutex_lock(&semaphore->mutex);
    semaphore->count = 1;
    pthread_cond_broadcast(&semaphore->condition);
    pthread_mutex_unlock(&semaphore->mutex);
    return pdTRUE;
}

/// @details Destroy the condition and mutex only after the worker can no longer
/// use them.
void vSemaphoreDelete(SemaphoreHandle_t semaphore)
{
    assert(semaphore != NULL);
    pthread_cond_destroy(&semaphore->condition);
    pthread_mutex_destroy(&semaphore->mutex);
    free(semaphore);
}

/// @brief Run the FreeRTOS callback in a real host worker thread.
static void (*worker_callback)(void *) = NULL;

/// @details Adapt the FreeRTOS task entry point to a host pthread callback.
static void *mock_thread_main(void *argument)
{
    worker_callback(argument);
    return NULL;
}

/// @details Enforce minimum worker stack and positive priority before starting
/// its thread.
BaseType_t xTaskCreate(void (*task)(void *), const char *name,
    uint32_t stack_size, void *argument, BaseType_t priority,
    TaskHandle_t *handle)
{
    worker_callback = task;
    assert(name != NULL && stack_size >= 3072u);
    assert(priority > 0);
    *handle = &fake_task;
    return pthread_create(&fake_task.thread, NULL,
        mock_thread_main, argument) == 0 ? pdPASS : pdFALSE;
}

/// @details A NULL task handle means the calling worker terminates itself.
void vTaskDelete(TaskHandle_t task)
{
    if(task == NULL) {
        pthread_exit(NULL);
    }
}

/// @details Yield time to asynchronous host workers in the test environment.
void vTaskDelay(TickType_t ticks)
{
    usleep(ticks * 1000u);
}

/// @details Reject a missing host configuration before claiming simulated USB
/// resources.
esp_err_t usb_host_install(const usb_host_config_t *config)
{
    return config == NULL ? ESP_ERR_INVALID_ARG : ESP_OK;
}

/// @details Count attempts and force repeated failures to test safe retry of
/// the final step.
esp_err_t usb_host_uninstall(void)
{
    atomic_fetch_add(&host_uninstall_attempts, 1);
    if(atomic_load(&host_uninstall_failures) > 0) {
        atomic_fetch_sub(&host_uninstall_failures, 1);
        return ESP_FAIL;
    }
    return ESP_OK;
}

/// @details Report a quiescent USB host after giving the worker a chance to
/// run.
esp_err_t usb_host_lib_handle_events(TickType_t ticks, uint32_t *flags)
{
    assert(ticks <= portMAX_DELAY);
    *flags = USB_HOST_LIB_EVENT_FLAGS_NO_CLIENTS |
        USB_HOST_LIB_EVENT_FLAGS_ALL_FREE;
    usleep(1000);
    return ESP_OK;
}

/// @details Provide a successful bulk-device free for the host lifecycle.
esp_err_t usb_host_device_free_all(void)
{
    return ESP_OK;
}

/// @details Capture the class callback; this test provides its own worker
/// thread.
esp_err_t msc_host_install(const msc_host_driver_config_t *config)
{
    assert(config->create_backround_task == false);
    event_callback = config->callback;
    callback_argument = config->callback_arg;
    return ESP_OK;
}

/// @details Wait for the event pump to acknowledge stopping before releasing
/// the class.
esp_err_t msc_host_uninstall(void)
{
    // Model the real MSC driver's blocking acknowledgement requirement.
    // This will fail if uninstall is called from the event-pump thread.
    atomic_store(&class_stop_requested, true);
    if(atomic_exchange(&class_uninstall_failures, 0) > 0) {
        return ESP_FAIL;
    }

    for(int attempt = 0; attempt < 200; attempt++) {
        if(atomic_load(&class_stop_acknowledged)) {
            return ESP_OK;
        }

        usleep(1000);
    }

    assert(!"MSC event pump stopped before acknowledging uninstallation");
    return ESP_ERR_TIMEOUT;
}

/// @details Deliver pending insertion/removal events and acknowledge a
/// requested shutdown.
esp_err_t msc_host_handle_events(TickType_t ticks)
{
    assert(ticks <= portMAX_DELAY);

    if(atomic_load(&class_stop_requested)) {
        atomic_store(&class_stop_acknowledged, true);
        return ESP_FAIL;
    }

    int pending = atomic_exchange(&pending_event, 0);

    if(pending == 1) {
        msc_host_event_t event = {
            .event = MSC_DEVICE_CONNECTED,
            .device.address = 1u
        };
        event_callback(&event, callback_argument);
    } else if(pending == 2) {
        msc_host_event_t event = {
            .event = MSC_DEVICE_DISCONNECTED,
            .device.handle = &fake_device
        };
        event_callback(&event, callback_argument);
    }

    return ESP_OK;
}

/// @details Create the one test MSC device corresponding to USB address one.
esp_err_t msc_host_install_device(uint8_t address,
    msc_host_device_handle_t *device)
{
    assert(address == 1u);
    *device = &fake_device;
    return ESP_OK;
}

/// @details Allow a one-shot device release error so cleanup must be retried.
esp_err_t msc_host_uninstall_device(msc_host_device_handle_t device)
{
    assert(device == &fake_device);
    if(atomic_exchange(&device_uninstall_failures, 0) > 0) {
        return ESP_FAIL;
    }
    return ESP_OK;
}

/// @details Refuse filesystem mounting when requested without formatting the
/// drive.
esp_err_t msc_host_vfs_register(msc_host_device_handle_t device,
    const char *mount_point, const esp_vfs_fat_mount_config_t *config,
    msc_host_vfs_handle_t *vfs)
{
    assert(device == &fake_device);
    assert(config->format_if_mount_failed == false);
    assert(mount_point != NULL);
    atomic_fetch_add(&mount_count, 1);

    if(atomic_load(&refuse_mount)) {
        return ESP_FAIL;
    }

    *vfs = &fake_vfs;
    return ESP_OK;
}

/// @details Count successful unmounts and inject transient failures
/// independently.
esp_err_t msc_host_vfs_unregister(msc_host_vfs_handle_t vfs)
{
    assert(vfs == &fake_vfs);
    if(atomic_exchange(&unmount_failures, 0) > 0) {
        return ESP_FAIL;
    }
    atomic_fetch_add(&unmount_count, 1);
    return ESP_OK;
}

/// @brief Wait briefly for the asynchronous worker's expected state.
/// @details Poll a bounded number of times so an unresponsive worker fails
/// visibly.
static void wait_for(kct_storage_controllers_usb *storage,
    kct_storage_controllers_usb_status expected)
{
    for(int attempt = 0; attempt < 200; attempt++) {
        if(kct_storage_controllers_usb_get_status(storage) == expected) {
            return;
        }
        usleep(10000);
    }

    assert(!"USB background state did not reach the expected value");
}

/// @brief Query USB state while deinitialisation closes the access gate.
/// @details The public entry guard must prevent semaphore use-after-free.
/// @details Continuously inspect public status while deinitialisation closes
/// access.
static void *mock_status_poller(void *argument)
{
    kct_storage_controllers_usb *storage = argument;
    while(atomic_load(&polling_active)) {
        kct_storage_controllers_usb_get_status(storage);
        kct_storage_controllers_usb_get_last_error(storage);
    }
    return NULL;
}

/// @brief Validate insertion, removal, mount failure and bounded text I/O.
/// @details A failed USB cleanup leaves objects valid for retry; successful
/// cleanup must release worker locks.
int main(void)
{
    // Drive arrival, ready, file-transfer and disconnect
    // states through synthetic host events and bounded waits.
    assert(kct_storage_controllers_usb_initialize(NULL) ==
        ESP_ERR_INVALID_ARG);

    kct_storage_controllers_usb_configuration configuration = {0};
    assert(kct_storage_controllers_usb_get_default_configuration(
        &configuration) == ESP_OK);
    assert(configuration.worker_stack_size_bytes >= 3072u);
    assert(configuration.maximum_open_files > 0u);

    char directory[] = "/tmp/kct-usb-host-XXXXXX";
    assert(mkdtemp(directory) != NULL);
    configuration.mount_point = directory;

    kct_storage_controllers_usb storage = {0};
    assert(kct_storage_controllers_usb_initialize_with_configuration(
        &storage, &configuration) == ESP_OK);

    assert(kct_storage_controllers_usb_get_status(&storage) ==
        KCT_STORAGE_CONTROLLERS_USB_WAITING);
    assert(kct_storage_controllers_usb_set(&storage, "hello.txt", "No") ==
        ESP_ERR_INVALID_STATE);

    // Publish an arrival event to the worker; poll for a state transition.
    atomic_store(&pending_event, 1);
    wait_for(&storage, KCT_STORAGE_CONTROLLERS_USB_MOUNTED);

    assert(kct_storage_controllers_usb_set(&storage,
        "hello.txt", "Hello USB test!\n") == ESP_OK);
    assert(kct_storage_controllers_usb_set(&storage,
        "../escape", "No") == ESP_ERR_INVALID_ARG);

    // The size guard must reject an oversized write before fopen().
    const size_t text_limit = KCT_STORAGE_CONTROLLERS_MAX_TEXT_BYTES;
    char *large_text = malloc(text_limit + 2u);
    char *large_output = malloc(text_limit + 1u);
    assert(large_text != NULL && large_output != NULL);
    memset(large_text, 'U', text_limit + 1u);
    large_text[text_limit + 1u] = '\0';
    assert(kct_storage_controllers_usb_set(&storage, "hello.txt",
        large_text) == ESP_ERR_INVALID_SIZE);

    // An exact-size write and read work; a too-large capacity is rejected.
    large_text[text_limit] = '\0';
    assert(kct_storage_controllers_usb_set(&storage, "limit.txt",
        large_text) == ESP_OK);
    assert(kct_storage_controllers_usb_get(&storage, "limit.txt",
        large_output, text_limit + 1u) == ESP_OK);
    assert(memcmp(large_output, large_text, text_limit + 1u) == 0);
    assert(kct_storage_controllers_usb_get(&storage, "limit.txt",
        large_output, text_limit) == ESP_ERR_INVALID_SIZE);
    assert(kct_storage_controllers_usb_get(&storage, "limit.txt",
        large_output, text_limit + 2u) == ESP_ERR_INVALID_SIZE);
    free(large_text);
    free(large_output);

    char data[96] = {0};
    assert(kct_storage_controllers_usb_get(&storage, "hello.txt", data,
        sizeof(data)) == ESP_OK);
    assert(strcmp(data, "Hello USB test!\n") == 0);
    // The original file must survive the rejected oversized write.
    assert(kct_storage_controllers_usb_get(&storage, "hello.txt", data,
        5u) == ESP_ERR_INVALID_SIZE);
    assert(kct_storage_controllers_usb_get(&storage, "missing.txt", data,
        sizeof(data)) == ESP_ERR_NOT_FOUND);

    // Disconnect must clear the mount point before accepting more file I/O.
    atomic_store(&pending_event, 2);
    wait_for(&storage, KCT_STORAGE_CONTROLLERS_USB_WAITING);
    assert(kct_storage_controllers_usb_get_mount_point(&storage) == NULL);

    // A device can be discovered but still fail filesystem registration.
    atomic_store(&refuse_mount, true);
    atomic_store(&pending_event, 1);
    wait_for(&storage, KCT_STORAGE_CONTROLLERS_USB_ERROR);
    assert(kct_storage_controllers_usb_get_last_error(&storage) != ESP_OK);

    // Once mounting works again, a new arrival should recover the device.
    atomic_store(&refuse_mount, false);
    atomic_store(&pending_event, 1);
    wait_for(&storage, KCT_STORAGE_CONTROLLERS_USB_MOUNTED);

    // F02: class uninstall fails once. A retry must skip the completed
    // unmount notification instead of waiting on its consumed semaphore.
    atomic_store(&unmount_failures, 1);
    atomic_store(&device_uninstall_failures, 1);
    atomic_store(&class_uninstall_failures, 1);
    atomic_store(&host_uninstall_failures, 1000);
    // Poll status from another thread while cleanup is in progress.
    pthread_t poller;
    atomic_store(&polling_active, true);
    assert(pthread_create(&poller, NULL, mock_status_poller, &storage) == 0);
    assert(kct_storage_controllers_usb_deinitialize(&storage) == ESP_FAIL);
    assert(kct_storage_controllers_usb_get_lifecycle(&storage) ==
        KCT_STORAGE_CONTROLLERS_USB_LIFECYCLE_CLEANUP_RETRY);
    assert(kct_storage_controllers_usb_get_cleanup_error(&storage) ==
        ESP_FAIL);
    assert(storage.initialized && storage.unmount_acknowledged);
    assert(storage.lock != NULL && storage.stopped != NULL);

    // F01: the class is now removed, but the worker is not allowed to stop
    // until USB Host uninstall succeeds. A timed-out caller keeps the state.
    assert(kct_storage_controllers_usb_deinitialize(&storage) == ESP_FAIL);
    assert(atomic_load(&storage.class_uninstalled));
    assert(storage.initialized && storage.stopped != NULL);
    assert(storage.host_installed && storage.lock != NULL);

    // The final cleanup attempt can now release the USB host library.
    atomic_store(&host_uninstall_failures, 0);
    assert(kct_storage_controllers_usb_deinitialize(&storage) == ESP_OK);
    atomic_store(&polling_active, false);
    pthread_join(poller, NULL);
    pthread_join(fake_task.thread, NULL);
    assert(atomic_load(&host_uninstall_attempts) >= 2);
    assert(!storage.initialized && storage.lock == NULL);
    assert(kct_storage_controllers_usb_get_lifecycle(&storage) ==
        KCT_STORAGE_CONTROLLERS_USB_LIFECYCLE_STOPPED);
    assert(kct_storage_controllers_usb_get_cleanup_error(&storage) == ESP_OK);
    assert(kct_storage_controllers_usb_get_status(&storage) ==
        KCT_STORAGE_CONTROLLERS_USB_STOPPED);
    assert(atomic_load(&class_stop_acknowledged));
    assert(atomic_load(&mount_count) == 3);
    assert(atomic_load(&unmount_count) == 2);

    // Only host test files are removed after both worker threads exit.
    char filepath[160] = {0};
    snprintf(filepath, sizeof(filepath), "%s/hello.txt", directory);
    unlink(filepath);
    snprintf(filepath, sizeof(filepath), "%s/limit.txt", directory);
    unlink(filepath);
    rmdir(directory);
    puts("PASS: USB connect/mount/read/write/unmount/reconnect");
    return 0;
}

// End of file.
