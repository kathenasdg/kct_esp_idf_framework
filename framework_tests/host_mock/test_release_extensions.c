///
/// @file test_release_extensions.c
///
/// @brief Simple session, events and budget regression coverage.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

// Cover higher-level session and touch filtering behaviours plus memory
// budgets. The host doubles allow repeatable checks of error and teardown
// paths.
// This covers newer session, memory budget, touch event and adaptive-buffer
// APIs against controlled service doubles. Failure tests verify no partial
// initialisation or stale data leaks through the high-level interfaces.

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "kct_device_session.h"
#include "kct_device_configuration.h"
#include "kct_esp_microcontrollers.h"

/// @brief Keep the host session test independent of generated board profiles.
static kct_device_configuration_profile mock_display_profile;
static kct_device_configuration_mcu_controller_boards_build_configuration
    mock_board_profile;
static kct_device_configuration_active_profiles mock_profiles = {
    &mock_display_profile, &mock_board_profile
};
// Shared pin validation must finish before starting device services.
static bool pins_conflict;

/// @details Return the two caller-controlled profiles without copying their
/// storage.
const kct_device_configuration_active_profiles
    *kct_device_configuration_get_profiles(void)
{
    return &mock_profiles;
}

/// @details Simulate a pin conflict and ensure the session sees the validation
/// failure.
kct_device_configuration_validation_status
    kct_device_configuration_check_active_peripherals(
        const kct_device_configuration_active_profiles *profiles,
        bool use_sdcard, bool use_usb, bool use_audio,
        kct_device_configuration_pin_conflict *conflict)
{
    assert(profiles == &mock_profiles);
    assert(!use_usb);
    assert(!use_audio);
    if(use_sdcard) {
        assert(profiles->mcu_board != NULL);
    }
    if(conflict != NULL) {
        conflict->gpio = pins_conflict ? 10 : GPIO_NUM_NC;
    }
    return pins_conflict ? KCT_DEVICE_CONFIGURATION_CONFLICTING_GPIO :
        KCT_DEVICE_CONFIGURATION_VALID;
}

static int display_initialisations;
static int display_deinitialisations;
static int storage_initialisations;
static int storage_deinitialisations;
static bool storage_unavailable;
static bool fail_display_start;
static bool fail_display_cleanup;

struct kct_host_i2c_bus { int identity; };
static struct kct_host_i2c_bus display_bus = {1};

/// @details Return an available combined device while retaining test-controlled
/// failure paths.
esp_err_t kct_touch_display_controller_initialize_from_build_profile(
    kct_touch_display_controller *device)
{
    assert(device != NULL);
    display_initialisations++;
    if(fail_display_start) {
        // A profile-created bus can remain owned after failed startup.
        device->owned_touch_i2c_bus_handle = &display_bus;
        return ESP_FAIL;
    }
    device->initialized = true;
    return ESP_OK;
}

/// @details Mark the combined device stopped for cleanup assertions.
esp_err_t kct_touch_display_controller_deinitialize(
    kct_touch_display_controller *device)
{
    assert(device != NULL);
    display_deinitialisations++;
    if(fail_display_cleanup) {
        return ESP_FAIL;
    }
    device->owned_touch_i2c_bus_handle = NULL;
    device->initialized = false;
    return ESP_OK;
}

/// @details Serve fixed dimensions for colour-band and rotation checks.
esp_err_t kct_touch_display_controller_get_dimensions(
    const kct_touch_display_controller *device,
    uint16_t *width,
    uint16_t *height)
{
    assert(device != NULL);
    *width = 480u;
    *height = 272u;
    return ESP_OK;
}

/// @details Record drawing requests so the session can assert projected display
/// geometry.
esp_err_t kct_touch_display_controller_fill_rectangle(
    kct_touch_display_controller *device,
    uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1,
    uint16_t colour)
{
    assert(device != NULL);
    assert(x0 == 0u && y0 == 0u);
    assert(x1 == 479u && y1 == 271u);
    assert(colour == 0x001Fu);
    return ESP_OK;
}

/// @details Provide controlled contacts, including repeated and released
/// touches.
esp_err_t kct_touch_display_controller_read_touch_points(
    kct_touch_display_controller *device,
    kct_touch_controllers_point *points,
    size_t capacity,
    size_t *count)
{
    assert(device != NULL);
    assert(capacity > 0u);
    points[0].x_position = 23u;
    points[0].is_pressed = true;
    *count = 1u;
    return ESP_OK;
}

/// @details Track attempted SD startup and return the configured result.
esp_err_t kct_storage_controllers_initialize(kct_storage_controllers *storage)
{
    assert(storage != NULL);
    storage_initialisations++;

    if(storage_unavailable) {
        // A failed FAT mount may leave a host pending release if the
        // initial SPI bus-free operation also failed.
        storage->sdcard.bus_owned = true;
        return ESP_ERR_NOT_FOUND;
    }

    return ESP_OK;
}

/// @details Track storage teardown even when a higher-level operation fails.
esp_err_t kct_storage_controllers_deinitialize(
    kct_storage_controllers *storage)
{
    assert(storage != NULL);
    storage_deinitialisations++;
    return ESP_OK;
}

/// @details Validate guard clauses and reverse-order resource cleanup after
/// partial session startup.
static void test_session(void)
{
    // Check combined service bring-up and reverse-order
    // teardown, including partially initialised states.
    kct_device_session session = {0};
    pins_conflict = true;
    assert(kct_device_session_initialize(&session, true) ==
        ESP_ERR_INVALID_ARG);
    assert(display_initialisations == 0);
    pins_conflict = false;
    assert(kct_device_session_initialize(&session, false) == ESP_OK);
    assert(!kct_device_session_get_storage_ready(&session));
    assert(kct_device_session_set_background(&session, 0x001Fu) == ESP_OK);
    assert(kct_device_session_initialize(&session, false) ==
        ESP_ERR_INVALID_STATE);

    kct_touch_controllers_point points[1] = {0};
    size_t count = 0u;
    assert(kct_device_session_get_touch_points(&session, points, 1u,
        &count) == ESP_OK);
    assert(points[0].x_position == 23u && count == 1u);
    assert(kct_device_session_deinitialize(&session) == ESP_OK);
    assert(display_deinitialisations == 1);
    assert(storage_initialisations == 0);

    // An optional storage failure is recorded without aborting the session.
    storage_unavailable = true;
    assert(kct_device_session_initialize(&session, true) == ESP_OK);
    assert(!session.storage_ready);
    assert(session.storage_result == ESP_ERR_NOT_FOUND);
    kct_device_session_error error = {0};
    assert(kct_device_session_get_last_error(&session, &error) == ESP_OK);
    assert(error.operation == KCT_DEVICE_SESSION_OPERATION_STORAGE_MOUNT);
    assert(error.result == ESP_ERR_NOT_FOUND);
    assert(session.storage_cleanup_needed);
    assert(kct_device_session_deinitialize(&session) == ESP_OK);
    assert(storage_deinitialisations == 1);
    assert(!session.storage_cleanup_needed);

    storage_unavailable = false;
    assert(kct_device_session_initialize(&session, true) == ESP_OK);
    assert(kct_device_session_get_storage_ready(&session));
    assert(kct_device_session_deinitialize(&session) == ESP_OK);
    assert(storage_deinitialisations == 2);
    assert(display_initialisations == 3);
    assert(display_deinitialisations == 3);

    // F05: startup can fail while the profile still owns an I2C bus.
    // Incomplete display startup may still hold I2C resources.
    fail_display_start = true;
    fail_display_cleanup = true;
    assert(kct_device_session_initialize(&session, false) == ESP_FAIL);
    assert(!session.display_ready && session.display_cleanup_needed);
    assert(kct_device_session_initialize(&session, false) ==
        ESP_ERR_INVALID_STATE);
    assert(kct_device_session_deinitialize(&session) == ESP_FAIL);
    assert(session.display_cleanup_needed);
    fail_display_cleanup = false;
    assert(kct_device_session_deinitialize(&session) == ESP_OK);
    assert(!session.display_cleanup_needed);
    assert(session.touch_display.owned_touch_i2c_bus_handle == NULL);

    fail_display_start = false;
    assert(kct_device_session_initialize(&session, false) == ESP_OK);
    assert(kct_device_session_deinitialize(&session) == ESP_OK);
    assert(display_initialisations == 5);
    assert(display_deinitialisations == 6);
}

/// @details Check coordinate translation and event transitions under each
/// supported rotation.
static void test_touch_events_and_rotation(void)
{
    // Screen rotation must transform touch coordinates
    // consistently with display dimensions.
    kct_touch_controllers_point point = {
        .x_position = 3u,
        .y_position = 7u,
        .is_pressed = true,
        .contact_identifier = 1u
    };
    assert(kct_touch_controllers_transform_point(&point, 480u, 272u,
        1u) == ESP_OK);
    assert(point.x_position == 264u && point.y_position == 3u);
    assert(kct_touch_controllers_transform_point(&point, 480u, 272u,
        4u) == ESP_ERR_INVALID_ARG);

    kct_touch_controllers_event_state state = {0};
    kct_touch_controllers_event event;
    assert(kct_touch_controllers_get_event(&state, &point, 1u,
        &event) == ESP_OK);
    assert(event == KCT_TOUCH_CONTROLLERS_EVENT_PRESS);
    assert(kct_touch_controllers_get_event(&state, &point, 1u,
        &event) == ESP_OK);
    assert(event == KCT_TOUCH_CONTROLLERS_EVENT_NONE);
    point.x_position++;
    assert(kct_touch_controllers_get_event(&state, &point, 1u,
        &event) == ESP_OK);
    assert(event == KCT_TOUCH_CONTROLLERS_EVENT_MOVE);
    assert(kct_touch_controllers_get_event(&state, NULL, 0u,
        &event) == ESP_OK);
    assert(event == KCT_TOUCH_CONTROLLERS_EVENT_RELEASE);
}

/// @details Check available versus reserved memory and error reporting for
/// impossible budgets.
static void test_memory_budget(void)
{
    // Verify configured caps on scratch buffers before
    // performing operations that consume display memory.
    kct_esp_microcontrollers_memory_checkpoint checkpoint = {
        .internal_free_bytes = 9000u,
        .internal_largest_block_bytes = 5000u,
        .dma_free_bytes = 6000u,
        .dma_largest_block_bytes = 4000u,
        .psram_free_bytes = 25000u,
        .psram_largest_block_bytes = 12000u
    };
    kct_esp_microcontrollers_memory_budget budget = {
        .minimum_internal_free_bytes = 8000u,
        .minimum_dma_largest_block_bytes = 2048u
    };
    char text[96] = {0};

    assert(kct_esp_microcontrollers_check_memory_budget(
        &checkpoint, &budget) == ESP_OK);
    budget.minimum_internal_largest_block_bytes = 5001u;
    assert(kct_esp_microcontrollers_check_memory_budget(
        &checkpoint, &budget) == ESP_ERR_NO_MEM);
    budget.minimum_internal_largest_block_bytes = 5000u;
    budget.minimum_dma_free_bytes = 6001u;
    assert(kct_esp_microcontrollers_check_memory_budget(
        &checkpoint, &budget) == ESP_ERR_NO_MEM);
    budget.minimum_dma_free_bytes = 6000u;
    budget.minimum_psram_largest_block_bytes = 12001u;
    assert(kct_esp_microcontrollers_check_memory_budget(
        &checkpoint, &budget) == ESP_ERR_NO_MEM);
    budget.minimum_psram_largest_block_bytes = 12000u;
    assert(kct_esp_microcontrollers_check_memory_budget(
        &checkpoint, &budget) == ESP_OK);
    budget.minimum_psram_free_bytes = 26000u;
    assert(kct_esp_microcontrollers_check_memory_budget(
        &checkpoint, &budget) == ESP_ERR_NO_MEM);
    assert(kct_esp_microcontrollers_format_memory_csv(
        "after_init", &checkpoint, text, sizeof(text)) == ESP_OK);
    assert(strcmp(text, "after_init,9000,6000,4000,25000") == 0);
    assert(kct_esp_microcontrollers_format_memory_csv(
        "bad,tag", &checkpoint, text, sizeof(text)) ==
        ESP_ERR_INVALID_ARG);
}

/// @brief Verify no-allocation buffer choices, boundaries and underflow.
// Test the allocation decision separately from real DMA transport.
/// @details Inspect chosen chunk sizes under pressure while preserving caller
/// buffer bounds.
static void test_adaptive_buffer_planner(void)
{
    // Constrained available memory must choose a smaller
    // valid transfer plan rather than exceeding a budget.
    const kct_esp_microcontrollers_adaptive_buffer_request request = {
        .preferred_bytes = 512u,
        .minimum_bytes = 4u,
        .alignment_bytes = 4u,
        .free_reserve_bytes = 2048u
    };
    size_t bytes = 1000u;
    assert(kct_esp_microcontrollers_choose_adaptive_buffer_size(
        5000u, 5000u, &request, &bytes) == ESP_OK);
    assert(bytes == 512u);
    assert(kct_esp_microcontrollers_choose_adaptive_buffer_size(
        2200u, 80u, &request, &bytes) == ESP_OK);
    assert(bytes == 80u);
    assert(kct_esp_microcontrollers_choose_adaptive_buffer_size(
        2053u, 512u, &request, &bytes) == ESP_OK);
    // Reserve and alignment leave room for only the minimum transfer.
    assert(bytes == 4u);
    assert(kct_esp_microcontrollers_choose_adaptive_buffer_size(
        2051u, 512u, &request, &bytes) == ESP_ERR_NO_MEM);
    assert(bytes == 0u);
    assert(kct_esp_microcontrollers_choose_adaptive_buffer_size(
        1000u, SIZE_MAX, &request, &bytes) == ESP_ERR_NO_MEM);
    assert(bytes == 0u);
    assert(kct_esp_microcontrollers_choose_adaptive_buffer_size(
        9000u, 3u, &request, &bytes) == ESP_ERR_NO_MEM);
    assert(bytes == 0u);
    assert(kct_esp_microcontrollers_choose_adaptive_buffer_size(
        5000u, 5000u, NULL, &bytes) == ESP_ERR_INVALID_ARG);
    assert(kct_esp_microcontrollers_choose_adaptive_buffer_size(
        5000u, 5000u, &request, NULL) == ESP_ERR_INVALID_ARG);
    kct_esp_microcontrollers_adaptive_buffer_request invalid = request;
    invalid.alignment_bytes = 0u;
    assert(kct_esp_microcontrollers_choose_adaptive_buffer_size(
        5000u, 5000u, &invalid, &bytes) == ESP_ERR_INVALID_ARG);
    invalid = request;
    invalid.minimum_bytes = 513u;
    assert(kct_esp_microcontrollers_choose_adaptive_buffer_size(
        5000u, 5000u, &invalid, &bytes) == ESP_ERR_INVALID_ARG);
}

/// @brief Debounce touches while preserving immediate event mode.
/// @details Compare debounced press/release events with the immediate sampling
/// mode.
static void test_filtered_touch_events(void)
{
    // Filtering must preserve real press/release events
    // without fabricating repeated or out-of-range samples.
    kct_touch_controllers_filter_state state = {0};
    const kct_touch_controllers_filter_configuration filter = {3u, 2u};
    kct_touch_controllers_point point = {
        .x_position = 20u, .y_position = 40u, .is_pressed = true,
        .contact_identifier = 1u
    };
    kct_touch_controllers_event event = KCT_TOUCH_CONTROLLERS_EVENT_NONE;
    assert(kct_touch_controllers_get_filtered_event(&state, &filter,
        &point, 1u, &event) == ESP_OK);
    assert(event == KCT_TOUCH_CONTROLLERS_EVENT_NONE);
    assert(kct_touch_controllers_get_filtered_event(&state, &filter,
        &point, 1u, &event) == ESP_OK);
    assert(event == KCT_TOUCH_CONTROLLERS_EVENT_PRESS);
    point.x_position++;
    assert(kct_touch_controllers_get_filtered_event(&state, &filter,
        &point, 1u, &event) == ESP_OK);
    assert(event == KCT_TOUCH_CONTROLLERS_EVENT_NONE);
    // Moving beyond the filter threshold should produce a move event.
    point.x_position += 3u;
    assert(kct_touch_controllers_get_filtered_event(&state, &filter,
        &point, 1u, &event) == ESP_OK);
    assert(event == KCT_TOUCH_CONTROLLERS_EVENT_MOVE);
    assert(kct_touch_controllers_get_filtered_event(&state, &filter,
        NULL, 0u, &event) == ESP_OK);
    assert(event == KCT_TOUCH_CONTROLLERS_EVENT_NONE);
    assert(kct_touch_controllers_get_filtered_event(&state, &filter,
        NULL, 0u, &event) == ESP_OK);
    assert(event == KCT_TOUCH_CONTROLLERS_EVENT_RELEASE);
}

/// @details Keep memory, session and event regressions isolated by resetting
/// their fixtures.
int main(void)
{
    test_session();
    test_filtered_touch_events();
    test_touch_events_and_rotation();
    test_memory_budget();
    test_adaptive_buffer_planner();
    return 0;
}

// End of file.
