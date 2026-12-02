///
/// @file main.c
///
/// @brief LVGL 9 touch test: a green STOP button turns red when pressed.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_timer.h"

#include "kct_device_session.h"
#include "kct_lvgl_system.h"

// The button event is handled on the same task as the LVGL update loop.
// Reporting stack usage after the callback avoids printing during drawing.
static bool stop_button_was_pressed = false;

/// @brief Turn the screen button red when the user touches it.
/// @note This is only a visual test. It is NOT an emergency stop and does
/// not disconnect power, stop a motor or protect a real machine.
static void stop_button_pressed(lv_event_t *event)
{
    // LVGL provides a typed target for button events in version 9.
    lv_obj_t *button = lv_event_get_target_obj(event);
    kct_lvgl_system_set_button_colour(button, 0xCC2222u);

    // Update the text using the label created by kct_lvgl_system_create_button.
    lv_obj_t *label = lv_obj_get_child(button, 0);
    if(label != NULL) {
        lv_label_set_text(label, "STOPPED");
        lv_obj_center(label);
    }
    // Do not print from this callback: it runs inside LVGL's draw task
    // and keeping the call stack shallow helps avoid another overflow.
    stop_button_was_pressed = true;
}

/// @brief Set up the configured touch display, then run LVGL in this task.
void app_main(void)
{
    // Static storage keeps large controller state off the main task stack.
    static kct_device_session device = {0};
    static kct_lvgl_system graphics = {0};

    // The test does not require an SD card.
    esp_err_t result = kct_device_session_initialize(&device, false);
    if(result != ESP_OK) {
        printf("Touch/display setup failed: %s\n", esp_err_to_name(result));
        kct_device_session_deinitialize(&device);
        return;
    }

    // The LVGL adapter borrows the ready KCT touch/display controller.
    // It does not change pin settings or take ownership of the hardware.
    result = kct_lvgl_system_initialize_touch_display(&graphics,
        &device.touch_display);
    if(result != ESP_OK) {
        printf("LVGL setup failed: %s\n", esp_err_to_name(result));
        kct_device_session_deinitialize(&device);
        return;
    }

    // A green button is clearly visible against a dark screen.
    lv_obj_set_style_bg_color(lv_screen_active(),
        lv_color_hex(0x202734u), LV_PART_MAIN);
    lv_obj_t *stop_button = kct_lvgl_system_create_button(&graphics, "STOP",
        210u, 110u);
    if(stop_button == NULL) {
        printf("Unable to create STOP button.\n");
        kct_lvgl_system_deinitialize(&graphics);
        kct_device_session_deinitialize(&device);
        return;
    }
    kct_lvgl_system_set_button_colour(stop_button, 0x179447u);

    // A flat button needs no rounded-corner masks or drawn shadow.
    // This reduces the work LVGL does when only the colour changes.
    lv_obj_set_style_radius(stop_button, 0, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(stop_button, 0, LV_PART_MAIN);

    // Respond when the screen is touched, rather than waiting for release.
    // Red is latched: lifting a finger does not return the button to green.
    lv_obj_add_event_cb(stop_button, stop_button_pressed,
        LV_EVENT_PRESSED, NULL);

    printf("Touch the green STOP button to turn it red.\n");
    bool first_draw_reported = false;
    while(true) {
        uint32_t next_delay_milliseconds = 10u;
        // Measure the time spent drawing so hardware performance can be
        // compared before and after a display-driver change.
        int64_t draw_started_microseconds = esp_timer_get_time();
        result = kct_lvgl_system_process(&graphics, &next_delay_milliseconds);
        uint32_t drawing_milliseconds = (uint32_t)(
            (esp_timer_get_time() - draw_started_microseconds) / 1000);
        if(result != ESP_OK) {
            printf("LVGL update failed: %s\n", esp_err_to_name(result));
            break;
        }
        // Measure stack use after LVGL has returned from drawing. ESP-IDF
        // reports the smallest remaining stack in bytes, not in words.
        // Check again after pressing the button because it redraws the label.
        if(!first_draw_reported || stop_button_was_pressed) {
            if(stop_button_was_pressed) {
                printf("STOP button pressed (screen demonstration only).\n");
            }
            unsigned long remaining_bytes =
                (unsigned long)uxTaskGetStackHighWaterMark(NULL);
            printf("LVGL drawing and input update: %lu ms\n",
                (unsigned long)drawing_milliseconds);
            printf("LVGL main task minimum free stack: %lu bytes\n",
                remaining_bytes);
            if(remaining_bytes < 2048u) {
                printf("WARNING: increase the main task stack size.\n");
            }
            first_draw_reported = true;
            stop_button_was_pressed = false;
        }

        // Give the display and other FreeRTOS tasks time to run.
        TickType_t ticks = pdMS_TO_TICKS(next_delay_millisecondss);
        vTaskDelay(ticks > 0u ? ticks : 1u);
    }

    // Always release LVGL before the hardware it borrows.
    kct_lvgl_system_deinitialize(&graphics);
    kct_device_session_deinitialize(&device);
}

// End of file.
