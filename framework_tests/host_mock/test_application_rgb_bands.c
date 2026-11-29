///
/// @file test_application_rgb_bands.c
///
/// @brief Exercise the real display test applications with fake screen bounds.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

// Link actual example entry points against a rectangle recorder. Every
// requested colour band must stay within screen bounds and cover the expected
// rows.
// The actual application entry points run against these display and session
// stubs. A longjmp ends their intentional loops so the test can inspect draw
// coordinates, colours and shutdown after both normal and failed drawing.

#include <assert.h>
#include <setjmp.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "freertos/task.h"
#include "kct_device_session.h"

// Link the two application entry points under different names. Keeping the
// actual application sources in the test catches changed rectangle boundaries.
void display_only_application(void);
void integrated_application(void);

/// @brief A single filled screen rectangle as observed by the host mock.
typedef struct {
    uint16_t left;
    uint16_t top;
    uint16_t right;
    uint16_t bottom;
    uint16_t colour;
} drawn_rectangle;

// Leave the applications' deliberate event loops at a controlled boundary.
static jmp_buf loop_exit;
static uint16_t screen_width;
static uint16_t screen_height;
static drawn_rectangle rectangles[3];
static size_t rectangle_count;
static size_t shutdown_count;
static size_t delay_count;
static size_t fail_on_rectangle;

/// @brief Record a single rectangle and optionally inject a drawing failure.
/// @details Retain inclusive drawing boundaries and RGB565 colours; an injected
/// error must propagate through either application.
static esp_err_t record_rectangle(uint16_t left, uint16_t top,
    uint16_t right, uint16_t bottom, uint16_t colour)
{
    assert(rectangle_count < 3u);
    drawn_rectangle *rectangle = &rectangles[rectangle_count++];
    *rectangle = (drawn_rectangle){left, top, right, bottom, colour};

    if(rectangle_count == fail_on_rectangle) {
        return ESP_FAIL;
    }

    return ESP_OK;
}

/// @details The display-only application receives an already available virtual
/// display.
esp_err_t kct_display_controllers_initialize_from_build_profile(
    kct_display_controllers *display)
{
    assert(display != NULL);
    return ESP_OK;
}

/// @details Report the selected test geometry rather than a physical panel
/// resolution.
esp_err_t kct_display_controllers_get_dimensions(
    const kct_display_controllers *display, uint16_t *width,
    uint16_t *height)
{
    assert(display != NULL);
    *width = screen_width;
    *height = screen_height;
    return ESP_OK;
}

/// @details Route drawing to the common rectangle recorder for
/// cross-application comparison.
esp_err_t kct_display_controllers_fill_rectangle(
    kct_display_controllers *display, uint16_t left, uint16_t top,
    uint16_t right, uint16_t bottom, uint16_t colour)
{
    assert(display != NULL);
    return record_rectangle(left, top, right, bottom, colour);
}

/// @details Record display-only shutdown after the loop exits or drawing fails.
esp_err_t kct_display_controllers_deinitialize(
    kct_display_controllers *display)
{
    assert(display != NULL);
    shutdown_count++;
    return ESP_OK;
}

/// @details Reject a missing session and confirm the integrated example
/// requests its storage service.
esp_err_t kct_device_session_initialize(kct_device_session *session,
    bool mount_sdcard)
{
    assert(session != NULL);
    assert(mount_sdcard);
    return ESP_OK;
}

/// @details Make storage unavailable to keep this test focused on colour bands.
bool kct_device_session_get_storage_ready(const kct_device_session *session)
{
    assert(session != NULL);
    return false;
}

/// @details Return a fixed no-storage error without changing the selected
/// screen geometry.
esp_err_t kct_device_session_get_last_error(
    const kct_device_session *session, kct_device_session_error *error)
{
    assert(session != NULL);
    error->result = ESP_ERR_NOT_FOUND;
    return ESP_OK;
}

/// @details Use the same dimensions for the combined device and standalone
/// display paths.
esp_err_t kct_touch_display_controller_get_dimensions(
    const kct_touch_display_controller *display, uint16_t *width,
    uint16_t *height)
{
    assert(display != NULL);
    *width = screen_width;
    *height = screen_height;
    return ESP_OK;
}

/// @details Both application variants must produce the same bounded rectangles.
esp_err_t kct_touch_display_controller_fill_rectangle(
    kct_touch_display_controller *display, uint16_t left, uint16_t top,
    uint16_t right, uint16_t bottom, uint16_t colour)
{
    assert(display != NULL);
    return record_rectangle(left, top, right, bottom, colour);
}

/// @details Supply no contacts so an idle screen is deterministic.
esp_err_t kct_device_session_get_touch_points(kct_device_session *session,
    kct_touch_controllers_point *points, size_t capacity, size_t *count)
{
    assert(session != NULL);
    assert(points != NULL);
    assert(capacity > 0u);
    *count = 0u;
    return ESP_OK;
}

/// @details Count cleanup by the integrated example independently of
/// display-only cleanup.
esp_err_t kct_device_session_deinitialize(kct_device_session *session)
{
    assert(session != NULL);
    shutdown_count++;
    return ESP_OK;
}

// These storage calls are linked but not exercised: the mock reports no card.
/// @details Link-time stand-in only; the scenario must not require a mounted SD
/// card.
esp_err_t kct_storage_controllers_set(const kct_storage_controllers *storage,
    const char *filename, const char *contents)
{
    (void)storage;
    (void)filename;
    (void)contents;
    return ESP_OK;
}

/// @details Link-time stand-in only; no file content is needed for these
/// drawings.
esp_err_t kct_storage_controllers_get(const kct_storage_controllers *storage,
    const char *filename, char *contents, size_t capacity)
{
    (void)storage;
    (void)filename;
    (void)contents;
    (void)capacity;
    return ESP_OK;
}

/// @details Offer a stable error string for the application failure print path.
const char *esp_err_to_name(esp_err_t result)
{
    (void)result;
    return "host mock error";
}

/// @details Count a loop iteration then transfer control back to the test
/// instead of sleeping forever.
void vTaskDelay(uint32_t ticks)
{
    assert(ticks > 0u);
    delay_count++;
    // Exit the application's intentional infinite loop after its first tick.
    longjmp(loop_exit, 1);
}

/// @brief Confirm complete screen coverage for a selected logical geometry.
/// @details Compare every recorded band against the chosen height; repeat with
/// a failed draw to check cleanup.
static void check_case(void (*application)(void), uint16_t width,
    uint16_t height, size_t failed_fill)
{
    // Run an application until the controlled test exit, then compare
    // its observed rectangle coverage with the requested screen dimensions.
    screen_width = width;
    screen_height = height;
    rectangle_count = 0u;
    shutdown_count = 0u;
    delay_count = 0u;
    fail_on_rectangle = failed_fill;

    if(setjmp(loop_exit) == 0) {
        application();
    }

    if(width == 0u || height < 3u) {
        assert(rectangle_count == 0u);
        assert(shutdown_count == 1u);
        assert(delay_count == 0u);
        return;
    }

    const uint16_t colours[3] = {0xF800u, 0x07E0u, 0x001Fu};
    size_t expected_count = failed_fill == 0u ? 3u : failed_fill;
    assert(rectangle_count == expected_count);
    assert(shutdown_count == (failed_fill != 0u ? 1u : 0u));
    assert(delay_count == (failed_fill != 0u ? 0u : 1u));

    for(size_t band = 0u; band < rectangle_count; band++) {
        const drawn_rectangle *r = &rectangles[band];
        assert(r->left == 0u);
        assert(r->right == width - 1u);
        assert(r->top == (uint32_t)height * band / 3u);
        assert(r->bottom == (uint32_t)height * (band + 1u) / 3u - 1u);
        assert(r->colour == colours[band]);
    }
}

/// @details Run each screen size through both application entry points to catch
/// divergent coordinate calculations.
int main(void)
{
    // Run the same geometry and error cases through both real examples
    // to ensure neither relies on the other's drawing implementation.
    void (*applications[2])(void) = {
        display_only_application, integrated_application
    };

    // Exercise both application entry points with identical geometries.
    for(size_t app = 0u; app < 2u; app++) {
        // Both divisible and non-divisible dimensions must fill every row.
        check_case(applications[app], 480u, 272u, 0u);
        check_case(applications[app], 272u, 480u, 0u);
        check_case(applications[app], 5u, 5u, 0u);
        // Invalid dimensions or a failed draw must stop cleanly.
        check_case(applications[app], 0u, 480u, 0u);
        check_case(applications[app], 480u, 2u, 0u);
        check_case(applications[app], 480u, 272u, 2u);
    }

    return 0;
}

// End of file.
