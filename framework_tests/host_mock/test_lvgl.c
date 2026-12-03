///
/// @file test_lvgl.c
///
/// @brief Verify the LVGL adapter's sizes, touch, drawing and cleanup.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

// Provide a minimal LVGL event/flush lifecycle and count display operations.
// Stub objects are not a full replacement for the LVGL rendering engine.
// The LVGL mock owns small in-memory handles and callback pointers only.
// The real framework LVGL bridge must create and free buffers, flush pixels,
// convert touch input and clean up correctly without a display panel.

#include <assert.h>
#include "kct_resource_configuration.h"
#include "kct_task_configuration.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "kct_lvgl_system.h"

int kct_rtos_mock_last_task_core(void);

// The test display keeps only the buffer and flush callback LVGL needs.
struct lv_display_t {
    lv_mock_flush_cb flush;
    void (*wait)(lv_display_t *);
    uint8_t *buffer;
    uint8_t *second;
    size_t bytes;
    int mode;
};
struct lv_indev_t {
    lv_mock_read_cb read;
};
struct lv_obj_t {
    uint32_t colour;
    struct lv_obj_t *child;
};
struct lv_event_t {
    lv_obj_t *target;
    void *user_data;
};

// Fixed handles make duplicate creation and balanced deletion observable.
static lv_display_t mock_display = {0};
static lv_indev_t mock_input = {0};
static lv_obj_t mock_screen = {0};
static lv_obj_t mock_button = {0};
static lv_obj_t mock_label = {0};
static lv_mock_tick_cb tick_callback = NULL;
static unsigned int alloc_count = 0u;
// Memory controls simulate unavailable PSRAM and a fragmented heap.
static bool mock_psram_present = true;
static bool mock_dma_failure;
static unsigned int native_submissions;
static unsigned int native_waits;
static unsigned int native_wait_failures;
static esp_err_t native_submit_result = ESP_OK;
static const uint8_t *native_pending_pixels;
static unsigned int native_retry_delays;
static size_t mock_largest_allocation = SIZE_MAX;
static unsigned int psram_allocations = 0u;
static unsigned int free_count = 0u;
static unsigned int flush_ready_count = 0u;
static unsigned int draw_count = 0u;
static unsigned int direct_count = 0u;
static unsigned int lease_count = 0u;
static unsigned int release_count = 0u;
static bool mock_stride_incompatible;
static bool mock_alignment_incompatible;
static bool mock_display_creation_failure;
static bool mock_input_creation_failure;
static esp_err_t mock_framebuffer_error = ESP_OK;
static esp_err_t mock_direct_error = ESP_OK;
static _Alignas(64) uint16_t native_framebuffer[64u * 48u];
static size_t last_count = 0u;
static uint16_t last_pixels[4] = {0};
static unsigned int touch_reads = 0u;
static bool touch_pressed = false;
static esp_err_t drawing_error = ESP_OK;
static esp_err_t input_error = ESP_OK;
static int32_t display_width = 0;
static int32_t display_height = 0;
static uint32_t now_milliseconds = 0u;
// A high GT911 INT line means no new falling-edge touch signal.
static int mock_touch_interrupt_level = 1;
/// @details Provide the deterministic pressed/released level used by the LVGL
/// input bridge.
int gpio_get_level(gpio_num_t pin)
{
    assert(pin == (gpio_num_t)3);
    return mock_touch_interrupt_level;
}

static lv_mock_event_cb button_event = NULL;

/// @details Account for allocated graphics buffers so teardown can prove no
/// leak.
uint8_t *heap_caps_malloc(size_t size, unsigned int flags)
{
    if((flags & MALLOC_CAP_DMA) != 0u && mock_dma_failure) return NULL;
    if((flags & MALLOC_CAP_SPIRAM) != 0u && !mock_psram_present) {
        return NULL;
    }
    if(size > mock_largest_allocation) {
        return NULL;
    }
    uint8_t *buffer = malloc(size);
    if(buffer != NULL) {
        alloc_count++;
        if((flags & MALLOC_CAP_SPIRAM) != 0u) {
            psram_allocations++;
        }
    }
    return buffer;
}
/// @details Balance the allocation count when an LVGL buffer is released.
void heap_caps_free(uint8_t *buffer)
{
    if(buffer != NULL) {
        free_count++;
        free(buffer);
    }
}
/// @details Supply the test clock for LVGL tick and frame-timing checks.
int64_t esp_timer_get_time(void)
{
    return (int64_t)now_milliseconds * 1000;
}

/// @details Stand in for LVGL initialisation; no renderer is started on the
/// host.
void lv_init(void) {}
/// @details Stand in for LVGL shutdown; resource checks use separate counters.
void lv_deinit(void) {}
/// @details Retain the tick callback and verify the bridge registers a time
/// source.
void lv_tick_set_cb(lv_mock_tick_cb callback) { tick_callback = callback; }
/// @details Record requested dimensions and return the static mock display
/// handle.
lv_display_t *lv_display_create(int32_t width, int32_t height)
{
    if(mock_display_creation_failure) return NULL;
    display_width = width;
    display_height = height;
    return &mock_display;
}
/// @details Zero the static display record so stale callbacks are not retained.
void lv_display_delete(lv_display_t *display)
{
    assert(display == &mock_display);
    memset(&mock_display, 0, sizeof(mock_display));
}
/// @details Check that the bridge selects RGB565 as its pixel representation.
void lv_display_set_color_format(lv_display_t *display, int format)
{
    assert(display == &mock_display);
    assert(format == LV_COLOR_FORMAT_RGB565);
}
/// @brief Provide the RGB565 stride/alignment used by the mock renderer.
uint32_t lv_draw_buf_width_to_stride(uint32_t width, int format)
{
    assert(format == LV_COLOR_FORMAT_RGB565);
    return width * 2u + (mock_stride_incompatible ? 4u : 0u);
}
void *lv_draw_buf_align(void *buffer, int format)
{
    assert(format == LV_COLOR_FORMAT_RGB565);
    return mock_alignment_incompatible ? (uint8_t *)buffer + 2u : buffer;
}
/// @details Record direct or partial rendering without allocating pixel memory.
void lv_display_set_buffers(lv_display_t *display, uint8_t *first,
    uint8_t *second, size_t bytes, int render_mode)
{
    assert(display == &mock_display && first != NULL);
    if(!KCT_LVGL_ASYNC_FLUSH) assert(second == NULL);
    assert(render_mode == LV_DISPLAY_RENDER_MODE_PARTIAL ||
        render_mode == LV_DISPLAY_RENDER_MODE_DIRECT);
    if(render_mode == LV_DISPLAY_RENDER_MODE_DIRECT) assert(second == NULL);
    display->mode = render_mode;
    display->buffer = first;
    display->second = second;
    display->bytes = bytes;
}
/// @details Capture the display flush callback for explicit testing.
void lv_display_set_flush_cb(lv_display_t *display, lv_mock_flush_cb callback)
{
    display->flush = callback;
}
void lv_display_set_flush_wait_cb(lv_display_t *display,
    void (*callback)(lv_display_t *))
{
    display->wait = callback;
}

/// @details Count completion notifications; each flush must eventually
/// acknowledge LVGL.
void lv_display_flush_ready(lv_display_t *display)
{
    assert(display == &mock_display);
    flush_ready_count++;
}
/// @details Create the fake touch input handle without hardware interaction.
lv_indev_t *lv_indev_create(void)
{
    return mock_input_creation_failure ? NULL : &mock_input;
}
/// @details Clear the static input record so its polling callback is not
/// retained.
void lv_indev_delete(lv_indev_t *input)
{
    assert(input == &mock_input);
    memset(&mock_input, 0, sizeof(mock_input));
}
/// @details Require a pointer input type for the touch/display bridge.
void lv_indev_set_type(lv_indev_t *input, int type)
{
    assert(input == &mock_input && type == LV_INDEV_TYPE_POINTER);
}
/// @details Associate touch input with the matching LVGL display.
void lv_indev_set_display(lv_indev_t *input, lv_display_t *display)
{
    assert(input == &mock_input && display == &mock_display);
}
/// @details Retain the polling callback that supplies translated touch
/// coordinates.
void lv_indev_set_read_cb(lv_indev_t *input, lv_mock_read_cb callback)
{
    input->read = callback;
}
/// @details Check the registered tick callback and return a fixed next-timer
/// delay.
static uint32_t mock_timer_delay = 12u;

uint32_t lv_timer_handler(void)
{
    assert(tick_callback() == now_milliseconds);
    return mock_timer_delay;
}
/// @details Supply an in-memory root object for the sample UI.
lv_obj_t *lv_screen_active(void) { return &mock_screen; }
/// @details Create a child control to test normal LVGL object ownership.
lv_obj_t *lv_button_create(lv_obj_t *parent)
{
    assert(parent == &mock_screen);
    return &mock_button;
}
/// @details Create label children so the example can run its UI setup path.
lv_obj_t *lv_label_create(lv_obj_t *parent)
{
    assert(parent == &mock_button);
    parent->child = &mock_label;
    return &mock_label;
}
/// @details Require positive button dimensions and the expected static handle.
void lv_obj_set_size(lv_obj_t *object, int32_t width, int32_t height)
{
    assert(object == &mock_button && width > 0 && height > 0);
}
/// @details Accept centring only an existing mock object.
void lv_obj_center(lv_obj_t *object) { assert(object != NULL); }
/// @details Check that the example provides text for its label.
void lv_label_set_text(lv_obj_t *object, const char *text)
{
    assert(object == &mock_label && text != NULL);
}
/// @details Assert that an object exists; static UI fixtures require no heap
/// release.
void lv_obj_delete(lv_obj_t *object) { assert(object != NULL); }
/// @details Retain the requested main-part colour for later assertions.
void lv_obj_set_style_bg_color(lv_obj_t *object, lv_color_t value, int part)
{
    assert(object != NULL && part == LV_PART_MAIN);
    object->colour = value;
}
/// @details Pass through the 24-bit colour value without conversion in the
/// stub.
lv_color_t lv_color_hex(uint32_t value) { return value; }
/// @details Retain a handler so user-event wiring can be checked without a
/// screen.
void lv_obj_add_event_cb(lv_obj_t *object, lv_mock_event_cb callback,
    int code, void *user_data)
{
    (void)user_data;
    assert(object == &mock_button && code == LV_EVENT_PRESSED);
    button_event = callback;
}
/// @details Expose the target attached to a synthetic LVGL event.
lv_obj_t *lv_event_get_target_obj(lv_event_t *event)
{
    return event->target;
}
/// @details Return event user data as provided at registration.
void *lv_event_get_user_data(lv_event_t *event)
{
    return event->user_data;
}
/// @details Return the label only for the first child index.
lv_obj_t *lv_obj_get_child(lv_obj_t *object, int32_t index)
{
    return index == 0 ? object->child : NULL;
}

/// @brief Mock the display lease contract; real lease is tested in test_fixes.
esp_err_t kct_display_controllers_rgb_acquire_framebuffer(
    kct_display_controllers *display, uint16_t **pixels, size_t *bytes)
{
    assert(display->configuration.bus == KCT_DISPLAY_CONTROLLERS_BUS_RGB);
    if(mock_framebuffer_error != ESP_OK) return mock_framebuffer_error;
    assert(!display->rgb_framebuffer_leased);
    display->rgb_framebuffer_leased = true;
    *pixels = native_framebuffer;
    *bytes = sizeof(native_framebuffer);
    lease_count++;
    return ESP_OK;
}
esp_err_t kct_display_controllers_rgb_flush_framebuffer(
    kct_display_controllers *display, const uint16_t *pixels,
    uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1)
{
    assert(display->rgb_framebuffer_leased && pixels == native_framebuffer);
    assert(x0 == 1u && y0 == 2u && x1 == 2u && y1 == 3u);
    assert(pixels[2u * 64u + 1u] == 0xF800u);
    direct_count++;
    return mock_direct_error;
}
esp_err_t kct_display_controllers_rgb_release_framebuffer(
    kct_display_controllers *display, const uint16_t *pixels)
{
    assert(display->rgb_framebuffer_leased && pixels == native_framebuffer);
    assert(mock_display.buffer == NULL);
    display->rgb_framebuffer_leased = false;
    release_count++;
    return ESP_OK;
}

/// @brief Replace the hardware driver to check the exact pixel handoff.
/// @details Check that flush clipping and RGB565 pixel counts reach the display
/// API.
esp_err_t kct_display_controllers_draw_rgb565(
    kct_display_controllers *display, uint16_t x0, uint16_t y0,
    uint16_t x1, uint16_t y1, const uint16_t *pixels, size_t capacity)
{
    assert(display->initialized && x0 == 1u && y0 == 2u);
    assert((x1 == 2u && y1 == 3u && capacity == 4u) ||
        (x1 == 1u && y1 == 2u && capacity == 1u));
    memcpy(last_pixels, pixels, capacity * sizeof(uint16_t));
    last_count = capacity;
    draw_count++;
    return drawing_error;
}

esp_err_t kct_display_controllers_transfer_submit(kct_display_controllers *display,
    uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1, const uint8_t *pixels,
    size_t bytes, kct_display_controllers_transfer *transfer)
{
    assert(display->qspi_device != NULL && display->async_transfer == NULL);
    assert(x0 == 1u && y0 == 2u && x1 == 2u && y1 == 3u && bytes == 8u);
    const uint8_t expected[] = {0xF8u, 0u, 0x07u, 0xE0u, 0u, 0x1Fu, 0xFFu, 0xFFu};
    assert(memcmp(pixels, expected, bytes) == 0);
    native_submissions++;
    if(native_submit_result != ESP_OK) return native_submit_result;
    display->async_transfer = transfer;
    native_pending_pixels = pixels;
    return ESP_OK;
}

esp_err_t kct_display_controllers_transfer_wait(kct_display_controllers *display,
    TickType_t ticks)
{
    assert(ticks == portMAX_DELAY && display->async_transfer != NULL);
    assert(native_pending_pixels[0] == 0xF8u && native_pending_pixels[1] == 0u);
    native_waits++;
    if(native_wait_failures != 0u) {
        native_wait_failures--;
        return ESP_ERR_TIMEOUT;
    }
    display->async_transfer = NULL;
    native_pending_pixels = NULL;
    return ESP_OK;
}

void vTaskDelay(uint32_t ticks)
{
    assert(ticks == 1u && native_pending_pixels != NULL);
    native_retry_delays++;
}

/// @brief Supply a single controller contact to the LVGL input adapter.
/// @details Return controlled touch points to test pressed and released state
/// translation.
esp_err_t kct_touch_display_controller_read_touch_points(
    kct_touch_display_controller *touch, kct_touch_controllers_point *points,
    size_t capacity, size_t *count)
{
    assert(touch->initialized && capacity == 1u);
    touch_reads++;
    if(input_error != ESP_OK) {
        return input_error;
    }
    *count = touch_pressed ? 1u : 0u;
    if(touch_pressed) {
        points[0].x_position = 25u;
        points[0].y_position = 30u;
        points[0].is_pressed = true;
    }
    return ESP_OK;
}

/// @brief Exercise ownership, polling, error reporting and drawing.
// Lifecycle accounting should remain balanced after every exit path.
/// @details Check creation, flush, touch input and orderly deletion as one
/// bridge lifecycle.
int main(void)
{
    // Run LVGL setup, flush and touch callback interactions
    // against counted mock handles and verify balanced teardown.
    kct_touch_display_controller touch = {0};
    kct_lvgl_system graphics = {0};
    touch.initialized = true;
    touch.display_device.initialized = true;
    touch.display_device.configuration.bus =
        KCT_DISPLAY_CONTROLLERS_BUS_HARDWARE_SPI;
    touch.display_device.active_width_pixels = 480u;
    touch.display_device.active_height_pixels = 272u;

    assert(kct_lvgl_system_initialize_touch_display(
        &graphics, &touch) == ESP_OK);
    assert(graphics.initialized && graphics.draw_buffer != NULL);
    // 32 KiB target gives 34 rows for a 480-pixel-wide RGB565 panel.
    assert(graphics.draw_buffer_bytes == 480u * 17u * 2u);
    if(KCT_LVGL_ASYNC_FLUSH) {
        assert(psram_allocations == 2u && mock_display.wait != NULL);
        assert(kct_rtos_mock_last_task_core() ==
            kct_task_configuration_resolve_core(KCT_LVGL_FLUSH_TASK_CORE));
    } else {
        assert(psram_allocations == 1u);
    }
    assert(display_width == 480 && display_height == 272);
    assert(kct_lvgl_system_initialize_touch_display(&graphics, &touch) ==
        ESP_ERR_INVALID_STATE);

    lv_obj_t *button = kct_lvgl_system_create_button(&graphics, "STOP", 180u,
        90u);
    assert(button == &mock_button);
    assert(kct_lvgl_system_set_button_colour(button, 0x00AA44u) == ESP_OK);
    assert(button->colour == 0x00AA44u);
    assert(kct_lvgl_system_set_button_colour(button, 0x1000000u) ==
        ESP_ERR_INVALID_ARG);

    // The first flush must pass an exact rectangle and host-order pixels.
    const uint16_t rgb565[4] = {0xF800u, 0x07E0u, 0x001Fu, 0xFFFFu};
    lv_area_t area = {.x1 = 1, .y1 = 2, .x2 = 2, .y2 = 3};
    mock_display.flush(&mock_display, &area, (uint8_t *)rgb565);
    if(mock_display.wait != NULL) mock_display.wait(&mock_display);
    assert(flush_ready_count == 1u && draw_count == 1u);
    assert(last_count == 4u);
    assert(memcmp(last_pixels, rgb565, sizeof(rgb565)) == 0);

    // Only a configured GT911 may enable the interrupt-aware mode.
    assert(kct_lvgl_system_set_touch_interrupt_aware(&graphics, true, 100u) ==
        ESP_ERR_NOT_SUPPORTED);
    touch.detected_touch_controller =
        KCT_TOUCH_CONTROLLERS_CONTROLLER_GT911;
    touch.gt911_interrupt_gpio_number = (gpio_num_t)3;
    touch.gt911_touch_interrupt_ready = true;
    assert(kct_lvgl_system_set_touch_interrupt_aware(&graphics, true, 100u) ==
        ESP_OK);
    const unsigned int touch_before_idle = touch_reads;
    lv_indev_data_t input = {0};
    mock_input.read(&mock_input, &input);
    assert(input.state == LV_INDEV_STATE_RELEASED);
    assert(touch_reads == touch_before_idle);
    // The periodic fallback reads even if the interrupt was missed.
    now_milliseconds += 100u;
    mock_input.read(&mock_input, &input);
    assert(touch_reads == touch_before_idle + 1u);
    // When the interrupt falls, input is read without a delay.
    mock_touch_interrupt_level = 0;
    touch_pressed = true;
    mock_input.read(&mock_input, &input);
    assert(input.state == LV_INDEV_STATE_PRESSED);
    assert(input.point.x == 25 && input.point.y == 30);
    assert(touch_reads == touch_before_idle + 2u);
    touch_pressed = false;
    mock_input.read(&mock_input, &input);
    assert(input.state == LV_INDEV_STATE_RELEASED);
    assert(kct_lvgl_system_set_touch_interrupt_aware(&graphics, false, 0u) ==
        ESP_OK);
    mock_touch_interrupt_level = 1;

    // A fixed clock verifies the returned handler delay deterministically.
    now_milliseconds = 1234u;
    uint32_t delay_milliseconds = 0u;
    assert(kct_lvgl_system_process(&graphics, &delay_milliseconds) == ESP_OK);
    mock_timer_delay = 250u;
    uint32_t deadline = 0u;
    assert(kct_lvgl_system_process_deadline(&graphics, &deadline) == ESP_OK);
    assert(deadline == (graphics.touch == NULL ? 250u : 20u));
    mock_timer_delay = 12u;
    assert(delay_milliseconds == 12u);

    // A failed flush should surface through the next LVGL process call.
    drawing_error = ESP_FAIL;
    mock_display.flush(&mock_display, &area, (uint8_t *)rgb565);
    if(mock_display.wait != NULL) mock_display.wait(&mock_display);
    assert(flush_ready_count == 2u);
    assert(kct_lvgl_system_process(&graphics, &delay_milliseconds) == ESP_FAIL);
    assert(kct_lvgl_system_deinitialize(&graphics) == ESP_OK);
    assert(alloc_count == free_count);

    // Simulate a board without PSRAM and a fragmented internal heap.
    // The graphics API must still initialise with an eight-row buffer.
    mock_psram_present = false;
    mock_largest_allocation = 10000u;
    assert(kct_lvgl_system_initialize_touch_display(
        &graphics, &touch) == ESP_OK);
    assert(graphics.draw_buffer_bytes == 480u * 8u * 2u);
    assert(kct_lvgl_system_deinitialize(&graphics) == ESP_OK);
    mock_largest_allocation = SIZE_MAX;
    mock_psram_present = true;
    assert(alloc_count == free_count);

    // Confirm a display-only instance does not install touch input.
    kct_display_controllers plain = {0};
    plain.initialized = true;
    plain.active_width_pixels = 240u;
    plain.active_height_pixels = 320u;
    assert(kct_lvgl_system_initialize_display(&graphics, &plain) == ESP_OK);
    assert(graphics.lvgl_input == NULL);
    assert(kct_lvgl_system_deinitialize(&graphics) == ESP_OK);
    assert(alloc_count == free_count);
    // Exercise both native serial transports with actual LVGL-owned draw memory.
    if(KCT_LVGL_ASYNC_FLUSH && KCT_DISPLAY_NATIVE_ASYNC) {
        for(unsigned int bus = 0u; bus < 2u; bus++) {
            plain.configuration.bus = bus == 0u ? KCT_DISPLAY_CONTROLLERS_BUS_HARDWARE_SPI :
                KCT_DISPLAY_CONTROLLERS_BUS_QSPI;
            plain.qspi_device = (spi_device_handle_t)&plain;
            assert(kct_lvgl_system_initialize_display(&graphics, &plain) == ESP_OK);
            assert(graphics.draw_buffer_bytes == 1920u && mock_display.second != NULL);
            const unsigned int ready = flush_ready_count;
            const unsigned int draws = draw_count;
            const unsigned int submits = native_submissions;
            memcpy(mock_display.buffer, rgb565, sizeof(rgb565));
            mock_display.flush(&mock_display, &area, mock_display.buffer);
            assert(native_submissions == submits + 1u && flush_ready_count == ready);
            assert(plain.async_transfer != NULL && draw_count == draws);
            assert(kct_lvgl_system_process(&graphics, NULL) == ESP_OK);
            assert(plain.async_transfer == NULL && flush_ready_count == ready + 1u);
            assert(memcmp(mock_display.buffer, rgb565, sizeof(rgb565)) == 0);
            // Failed admission restores host order before synchronous fallback.
            native_submit_result = ESP_ERR_TIMEOUT;
            memcpy(mock_display.second, rgb565, sizeof(rgb565));
            drawing_error = ESP_OK;
            mock_display.flush(&mock_display, &area, mock_display.second);
            assert(draw_count == draws + 1u && flush_ready_count == ready + 2u);
            assert(memcmp(last_pixels, rgb565, sizeof(rgb565)) == 0);
            native_submit_result = ESP_OK;
            // Odd pixel counts cannot be queued: use the original host-order drawing path.
            const lv_area_t odd = {.x1 = 1, .y1 = 2, .x2 = 1, .y2 = 2};
            mock_display.flush(&mock_display, &odd, mock_display.second);
            assert(draw_count == draws + 2u && flush_ready_count == ready + 3u);
            assert(native_submissions == submits + 2u && last_count == 1u);
            assert(last_pixels[0] == rgb565[0]);
            // Teardown must drain before freeing; an error retains the borrowed buffer.
            mock_display.flush(&mock_display, &area, mock_display.second);
            native_wait_failures = 1u;
            assert(kct_lvgl_system_deinitialize(&graphics) == ESP_OK);
            assert(plain.async_transfer == NULL && native_pending_pixels == NULL);
            assert(flush_ready_count == ready + 4u && alloc_count == free_count);
        }
        assert(native_waits == 6u && native_retry_delays == 2u);
        // DMA allocation failure selects the original worker path instead.
        mock_dma_failure = true;
        assert(kct_lvgl_system_initialize_display(&graphics, &plain) == ESP_OK);
        assert(graphics.draw_buffer_bytes > 1920u && mock_display.wait != NULL);
        assert(kct_lvgl_system_deinitialize(&graphics) == ESP_OK);
        mock_dma_failure = false;
        assert(alloc_count == free_count);
        plain.qspi_device = NULL;
    }
    // RGB always borrows driver memory, even when every allocation fails.
    plain.configuration.bus = KCT_DISPLAY_CONTROLLERS_BUS_RGB;
    plain.active_width_pixels = 64u;
    plain.active_height_pixels = 48u;
    mock_largest_allocation = 0u;
    const unsigned int alloc_before = alloc_count;
    const unsigned int free_before = free_count;
    const unsigned int copies_before = draw_count;
    mock_framebuffer_error = ESP_ERR_NOT_SUPPORTED;
    assert(kct_lvgl_system_initialize_display(&graphics, &plain) ==
        ESP_ERR_NOT_SUPPORTED);
    assert(!graphics.initialized && alloc_count == alloc_before);
    mock_framebuffer_error = ESP_OK;
    mock_stride_incompatible = true;
    assert(kct_lvgl_system_initialize_display(&graphics, &plain) ==
        ESP_ERR_NOT_SUPPORTED);
    assert(!plain.rgb_framebuffer_leased && lease_count == release_count);
    mock_stride_incompatible = false;
    mock_alignment_incompatible = true;
    assert(kct_lvgl_system_initialize_display(&graphics, &plain) ==
        ESP_ERR_NOT_SUPPORTED);
    assert(!plain.rgb_framebuffer_leased && lease_count == release_count);
    mock_alignment_incompatible = false;
    mock_display_creation_failure = true;
    assert(kct_lvgl_system_initialize_display(&graphics, &plain) ==
        ESP_ERR_NO_MEM);
    assert(!plain.rgb_framebuffer_leased && lease_count == release_count);
    mock_display_creation_failure = false;
    touch.display_device = plain;
    mock_input_creation_failure = true;
    assert(kct_lvgl_system_initialize_touch_display(&graphics, &touch) ==
        ESP_ERR_NO_MEM);
    assert(!touch.display_device.rgb_framebuffer_leased &&
        lease_count == release_count);
    mock_input_creation_failure = false;
    // buffer_rows is irrelevant for native RGB; the whole panel is borrowed.
    assert(kct_lvgl_system_initialize(&graphics, &plain, NULL, 200u) ==
        ESP_OK);
    assert(graphics.rgb_direct_rendering_enabled &&
        plain.rgb_framebuffer_leased);
    assert(mock_display.mode == LV_DISPLAY_RENDER_MODE_DIRECT);
    assert(mock_display.buffer == (uint8_t *)native_framebuffer);
    assert(mock_display.bytes == sizeof(native_framebuffer));
    assert(mock_display.wait == NULL);
    native_framebuffer[2u * 64u + 1u] = 0xF800u;
    const unsigned int ready_before = flush_ready_count;
    mock_display.flush(&mock_display, &area, mock_display.buffer);
    assert(direct_count == 1u && flush_ready_count == ready_before + 1u);
    assert(draw_count == copies_before);
    mock_direct_error = ESP_FAIL;
    mock_display.flush(&mock_display, &area, mock_display.buffer);
    assert(direct_count == 2u && flush_ready_count == ready_before + 2u);
    assert(kct_lvgl_system_process(&graphics, NULL) == ESP_FAIL);
    assert(kct_lvgl_system_deinitialize(&graphics) == ESP_OK);
    assert(!plain.rgb_framebuffer_leased && lease_count == release_count);
    mock_direct_error = ESP_OK;
    assert(kct_lvgl_system_initialize_display(&graphics, &plain) == ESP_OK);
    mock_display.flush(&mock_display, &area, (uint8_t *)rgb565);
    assert(direct_count == 2u && draw_count == copies_before);
    assert(kct_lvgl_system_process(&graphics, NULL) == ESP_ERR_INVALID_ARG);
    assert(kct_lvgl_system_deinitialize(&graphics) == ESP_OK);
    assert(lease_count == release_count && alloc_count == alloc_before &&
        free_count == free_before);
    return 0;
}

// End of file.
