///
/// @file kct_lvgl_system.c
///
/// @brief LVGL 9 display flush, touch polling and simple widget helpers.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "driver/gpio.h"

#include "kct_lvgl_system.h"

enum {
    // Keep the default buffer near 32 KiB, regardless of panel width.
    // Applications may explicitly request up to 128 rows when appropriate.
    KCT_LVGL_SYSTEM_DEFAULT_BUFFER_BYTES = 32768,
    KCT_LVGL_SYSTEM_MINIMUM_ROWS = 8,
    KCT_LVGL_SYSTEM_MAXIMUM_ROWS = 128,
    KCT_LVGL_SYSTEM_MAXIMUM_POLL_MS = 20
};

// LVGL is a global, single-threaded library. Deliberately support one
// active KCT graphics instance rather than hiding a task or locking policy.
static kct_lvgl_system *kct_lvgl_system_active = NULL;

/// @brief Give LVGL a millisecond clock without a separate software timer.
static uint32_t kct_lvgl_system_clock_milliseconds(void)
{
    return (uint32_t)((uint64_t)esp_timer_get_time() / 1000u);
}

/// @brief Move a completed RGB565 LVGL area to the hardware controller.
/// @details The drawing buffer belongs to LVGL and is valid until flush_ready.
/// All coordinates are checked before they are converted to unsigned values.
/// Even a failed write must signal ready to prevent LVGL from hanging.
static void kct_lvgl_system_flush(lv_display_t *lvgl_display,
    const lv_area_t *area, uint8_t *pixel_bytes)
{
    kct_lvgl_system *ui = kct_lvgl_system_active;
    if(ui == NULL || ui->lvgl_display != lvgl_display ||
        ui->display == NULL || area == NULL || pixel_bytes == NULL) {
        lv_display_flush_ready(lvgl_display);
        return;
    }

    if(ui->last_error == ESP_OK) {
        if(area->x1 < 0 || area->y1 < 0 ||
            area->x2 < area->x1 || area->y2 < area->y1 ||
            area->x2 >= ui->display->active_width_pixels ||
            area->y2 >= ui->display->active_height_pixels) {
            ui->last_error = ESP_ERR_INVALID_ARG;
        } else {
            size_t width = (size_t)(area->x2 - area->x1 + 1);
            size_t height = (size_t)(area->y2 - area->y1 + 1);
            if(height > SIZE_MAX / width) {
                ui->last_error = ESP_ERR_INVALID_SIZE;
            } else {
                // A partial LVGL buffer is tightly packed, in native RGB565.
                // It is suitably aligned by heap_caps_malloc below.
                const uint16_t *pixels = (const uint16_t *)pixel_bytes;
                ui->last_error = kct_display_controllers_draw_rgb565(
                    ui->display, (uint16_t)area->x1, (uint16_t)area->y1,
                    (uint16_t)area->x2, (uint16_t)area->y2, pixels,
                    width * height);
            }
        }
    }

    lv_display_flush_ready(lvgl_display);
}

/// @brief Read one primary touch contact, returning released on a bad read.
/// @note Only the single task calling lv_timer_handler may read input here.
static void kct_lvgl_system_read_touch(lv_indev_t *input,
    lv_indev_data_t *data)
{
    kct_lvgl_system *ui = kct_lvgl_system_active;
    data->state = LV_INDEV_STATE_RELEASED;
    if(ui == NULL || ui->lvgl_input != input || ui->touch == NULL) {
        return;
    }

    // The supported board uses a falling-edge GT911 interrupt. A periodic
    // fallback also checks for missed pulses and unexpected pin states.
    // Never suppress polling during a held finger: release must be detected.
    const uint32_t now_ms = kct_lvgl_system_clock_milliseconds();
    if(ui->touch_interrupt_aware && !ui->touch_was_pressed &&
        (uint32_t)(now_ms - ui->touch_last_read_ms) <
            ui->touch_idle_fallback_ms &&
        gpio_get_level(ui->touch->gt911_touch_interrupt_gpio) != 0) {
        return;
    }
    ui->touch_last_read_ms = now_ms;
    kct_touch_controllers_point points[5] = {0};
    size_t count = 0u;
    esp_err_t result = kct_touch_display_controller_read_touch_points(
        ui->touch, points, 5u, &count);
    if(result != ESP_OK) {
        // A read error does not leave LVGL thinking the screen is held.
        if(ui->last_error == ESP_OK) {
            ui->last_error = result;
        }

        return;
    }

    if(count == 0u || !points[0].is_pressed) {
        ui->touch_was_pressed = false;
        return;
    }
    ui->touch_was_pressed = true;

    // Touch coordinates have already been mapped to the active orientation
    // by the KCT touch controller. Clamp for malformed controller reports.
    const uint16_t width = ui->display->active_width_pixels;
    const uint16_t height = ui->display->active_height_pixels;
    if(width == 0u || height == 0u) {
        ui->last_error = ESP_ERR_INVALID_SIZE;
        return;
    }

    data->point.x = points[0].x_position < width ?
        points[0].x_position : width - 1u;
    data->point.y = points[0].y_position < height ?
        points[0].y_position : height - 1u;
    data->state = LV_INDEV_STATE_PRESSED;
}

/// @brief Clean up an unsuccessful initialisation without touching the panel.
static void kct_lvgl_system_release_lvgl_objects(kct_lvgl_system *ui)
{
    if(ui->lvgl_input != NULL) {
        lv_indev_delete(ui->lvgl_input);
        ui->lvgl_input = NULL;
    }

    if(ui->lvgl_display != NULL) {
        lv_display_delete(ui->lvgl_display);
        ui->lvgl_display = NULL;
    }

    if(ui->draw_buffer != NULL) {
        heap_caps_free(ui->draw_buffer);
        ui->draw_buffer = NULL;
    }

    ui->draw_buffer_bytes = 0u;
}

/// @brief Register a KCT panel and optional touch input with LVGL 9.
esp_err_t kct_lvgl_system_initialize(kct_lvgl_system *ui,
    kct_display_controllers *display,
    kct_touch_display_controller *touch, uint16_t buffer_rows)
{
    if(ui == NULL || display == NULL || !display->initialized ||
        display->active_width_pixels == 0u ||
        display->active_height_pixels == 0u) {
        return ESP_ERR_INVALID_ARG;
    }

    if(ui->initialized || kct_lvgl_system_active != NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    if(touch != NULL && (!touch->initialized ||
        &touch->display_device != display)) {
        return ESP_ERR_INVALID_ARG;
    }

    if(buffer_rows > KCT_LVGL_SYSTEM_MAXIMUM_ROWS) {
        return ESP_ERR_INVALID_ARG;
    }

    // Keep the panel and its I2C bus under the caller's ownership. This
    // object owns only the LVGL registrations and drawing buffer.
    memset(ui, 0, sizeof(*ui));
    const size_t row_bytes = (size_t)display->active_width_pixels * 2u;
    // Derive the automatic row count from the *actual* panel width. This
    // avoids reserving a full 128-row canvas on wide RGB565 displays.
    size_t rows = buffer_rows;
    if(rows == 0u) {
        rows = KCT_LVGL_SYSTEM_DEFAULT_BUFFER_BYTES / row_bytes;
        if(rows < KCT_LVGL_SYSTEM_MINIMUM_ROWS) {
            rows = KCT_LVGL_SYSTEM_MINIMUM_ROWS;
        }
        if(rows > KCT_LVGL_SYSTEM_MAXIMUM_ROWS) {
            rows = KCT_LVGL_SYSTEM_MAXIMUM_ROWS;
        }
    }
    if(rows > display->active_height_pixels) {
        rows = display->active_height_pixels;
    }
    size_t buffer_size = row_bytes * rows;
    while(rows != 0u) {
        // Drawing memory is not DMA memory. Place larger buffers in PSRAM
        // where supported, keeping internal RAM free for QSPI DMA transfers.
        ui->draw_buffer = heap_caps_malloc(buffer_size,
            MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if(ui->draw_buffer == NULL) {
            // Boards without PSRAM use ordinary byte-addressable RAM.
            ui->draw_buffer = heap_caps_malloc(buffer_size,
                MALLOC_CAP_8BIT);
        }

        if(ui->draw_buffer != NULL) {
            break;
        }

        // Smaller buffers remain fully supported under memory pressure.
        rows /= 2u;
        buffer_size = row_bytes * rows;
    }

    if(ui->draw_buffer == NULL) {
        return ESP_ERR_NO_MEM;
    }

    ui->draw_buffer_bytes = buffer_size;
    ui->display = display;
    ui->touch = touch;
    ui->last_error = ESP_OK;

    lv_init();
    lv_tick_set_cb(kct_lvgl_system_clock_milliseconds);
    ui->lvgl_display = lv_display_create(display->active_width_pixels,
        display->active_height_pixels);
    if(ui->lvgl_display == NULL) {
        kct_lvgl_system_release_lvgl_objects(ui);
        lv_deinit();
        return ESP_ERR_NO_MEM;
    }

    lv_display_set_color_format(ui->lvgl_display, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(ui->lvgl_display, ui->draw_buffer, NULL,
        ui->draw_buffer_bytes, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(ui->lvgl_display, kct_lvgl_system_flush);

    if(touch != NULL) {
        ui->lvgl_input = lv_indev_create();
        if(ui->lvgl_input == NULL) {
            kct_lvgl_system_release_lvgl_objects(ui);
            lv_deinit();
            return ESP_ERR_NO_MEM;
        }
        lv_indev_set_type(ui->lvgl_input, LV_INDEV_TYPE_POINTER);
        lv_indev_set_display(ui->lvgl_input, ui->lvgl_display);
        lv_indev_set_read_cb(ui->lvgl_input, kct_lvgl_system_read_touch);
    }

    // Set this only after all setup succeeded. LVGL callbacks then find
    // exactly one live adapter and cannot see partially-created objects.
    ui->initialized = true;
    kct_lvgl_system_active = ui;

    // The QSPI controller owns its two DMA buffers from display startup.
    // LVGL borrows the display; it must not allocate or free those buffers.
    return ESP_OK;
}

/// @brief Provide the common combined-controller setup in a single call.
esp_err_t kct_lvgl_system_initialize_touch_display(kct_lvgl_system *ui,
    kct_touch_display_controller *touch_display)
{
    if(touch_display == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    return kct_lvgl_system_initialize(ui, &touch_display->display_device,
        touch_display, 0u);
}

/// @brief Enable optional GT911 pin checks between ordinary I2C reads.
esp_err_t kct_lvgl_system_set_touch_interrupt_aware(kct_lvgl_system *ui,
    bool enabled, uint16_t idle_fallback_ms)
{
    if(ui == NULL || !ui->initialized || kct_lvgl_system_active != ui) {
        return ESP_ERR_INVALID_STATE;
    }

    if(enabled && (ui->touch == NULL ||
        !ui->touch->gt911_touch_interrupt_ready ||
        ui->touch->detected_touch_controller !=
            KCT_TOUCH_CONTROLLERS_CONTROLLER_GT911 ||
        !GPIO_IS_VALID_GPIO(ui->touch->gt911_touch_interrupt_gpio))) {
        return ESP_ERR_NOT_SUPPORTED;
    }

    ui->touch_interrupt_aware = enabled;
    ui->touch_idle_fallback_ms = idle_fallback_ms == 0u ? 100u :
        idle_fallback_ms;
    ui->touch_last_read_ms = kct_lvgl_system_clock_milliseconds();

    return ESP_OK;
}

/// @brief Offer the same graphics API for displays without touch.
esp_err_t kct_lvgl_system_initialize_display(kct_lvgl_system *ui,
    kct_display_controllers *display)
{
    return kct_lvgl_system_initialize(ui, display, NULL, 0u);
}

/// @brief Run LVGL once and tell the caller when to run it again.
esp_err_t kct_lvgl_system_process(kct_lvgl_system *ui, uint32_t *next_delay_ms)
{
    if(ui == NULL || !ui->initialized || kct_lvgl_system_active != ui) {
        return ESP_ERR_INVALID_STATE;
    }

    if(ui->last_error != ESP_OK) {
        return ui->last_error;
    }

    uint32_t suggested_delay = lv_timer_handler();
    if(next_delay_ms != NULL) {
        if(suggested_delay == 0u) {
            suggested_delay = 1u;
        }
        *next_delay_ms = suggested_delay > KCT_LVGL_SYSTEM_MAXIMUM_POLL_MS ?
            KCT_LVGL_SYSTEM_MAXIMUM_POLL_MS : suggested_delay;
    }

    return ui->last_error;
}

/// @brief Release LVGL memory without shutting down caller-owned hardware.
esp_err_t kct_lvgl_system_deinitialize(kct_lvgl_system *ui)
{
    if(ui == NULL || !ui->initialized || kct_lvgl_system_active != ui) {
        return ESP_ERR_INVALID_STATE;
    }

    kct_lvgl_system_active = NULL;
    kct_lvgl_system_release_lvgl_objects(ui);
    lv_deinit();
    memset(ui, 0, sizeof(*ui));

    return ESP_OK;
}

/// @brief Create a plain centred button and its LVGL-owned text label.
lv_obj_t *kct_lvgl_system_create_button(kct_lvgl_system *ui, const char *label,
    uint16_t width, uint16_t height)
{
    if(ui == NULL || !ui->initialized || kct_lvgl_system_active != ui ||
        label == NULL || width == 0u || height == 0u) {
        return NULL;
    }

    lv_obj_t *button = lv_button_create(lv_screen_active());
    if(button == NULL) {
        return NULL;
    }

    lv_obj_set_size(button, width, height);
    lv_obj_center(button);
    lv_obj_t *text = lv_label_create(button);
    if(text == NULL) {
        lv_obj_delete(button);
        return NULL;
    }

    lv_label_set_text(text, label);
    lv_obj_center(text);

    return button;
}

/// @brief Allow application colour changes without needing LVGL style code.
esp_err_t kct_lvgl_system_set_button_colour(lv_obj_t *button, uint32_t rgb)
{
    if(button == NULL || rgb > 0xFFFFFFu) {
        return ESP_ERR_INVALID_ARG;
    }

    lv_obj_set_style_bg_color(button, lv_color_hex(rgb), LV_PART_MAIN);

    return ESP_OK;
}

// End of file.
