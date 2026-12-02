///
/// @file main.c
///
/// @brief LVGL night sky with colourful rockets and a true redraw FPS meter.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "kct_device_session.h"
#include "kct_lvgl_system.h"

#include "colorworks_animation.h"

// Use permanent LVGL objects for every rocket, trail and spark. Recycling
// these objects avoids heap allocation and fragmentation during playback.
typedef struct {
    lv_obj_t *head;
    lv_obj_t *glow;
    lv_obj_t *trail;
    lv_obj_t *sparks[KCT_COLORWORKS_SPARKS];
    kct_colorworks_phase last_phase;
} kct_colorworks_rocket_view;

typedef struct {
    kct_colorworks_animation animation;
    kct_colorworks_rocket_view rockets[KCT_COLORWORKS_MAX_ROCKETS];
    lv_obj_t *fps_label;
    lv_obj_t *salvo_label;
    uint32_t completed_frames;
    uint32_t displayed_fps;
    int64_t fps_window_milliseconds;
    int64_t last_animation_milliseconds;
    bool drawn_in_refresh;
} kct_colorworks_view;

static kct_device_session device = {0};
static kct_lvgl_system graphics = {0};
static kct_colorworks_view view = {0};

// Saturated RGB colours are considerably clearer on RGB565 LCDs than
// small variations of muted tones. The mixed bursts use all eight shades.
static const uint32_t colours[8] = {
    0xFF477Eu, 0xFFB347u, 0x52D6FFu, 0xC58AFFu,
    0x60FFAAu, 0xFFE66Du, 0xFF7748u, 0xF2F7FFu
};

/// @brief Allocate one flat LVGL dot without rounded-corner shadows.
static lv_obj_t *make_dot(lv_obj_t *parent, int32_t diameter,
    uint32_t colour)
{
    lv_obj_t *dot = lv_obj_create(parent);
    if(dot == NULL) {
        return NULL;
    }

    lv_obj_set_size(dot, diameter, diameter);
    lv_obj_set_style_pad_all(dot, 0, LV_PART_MAIN);
    lv_obj_set_style_border_width(dot, 0, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(dot, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_color(dot, lv_color_hex(colour), LV_PART_MAIN);
    lv_obj_remove_flag(dot, LV_OBJ_FLAG_SCROLLABLE);

    return dot;
}

/// @brief Add a calm star field behind the moving objects.
static bool build_stars(lv_obj_t *screen, int32_t width, int32_t height)
{
    uint32_t seed = 0x7F24D39Bu;
    for(uint32_t index = 0u; index < 34u; index++) {
        seed = seed * 1664525u + 1013904223u;
        int32_t x = (int32_t)(seed % (uint32_t)(width - 8));
        seed = seed * 1664525u + 1013904223u;
        int32_t y = 36 + (int32_t)(seed % (uint32_t)(height - 83));
        uint32_t colour = index % 3u == 0u ? 0x9CB5DDu :
            (index % 3u == 1u ? 0x56719Bu : 0xDFEBFFu);

        lv_obj_t *star = make_dot(screen, index % 5u == 0u ? 3 : 2, colour);
        if(star == NULL) {
            return false;
        }
        lv_obj_set_pos(star, x, y);
    }

    return true;
}

/// @brief Draw a horizon silhouette beneath the launch positions.
static bool build_horizon(lv_obj_t *screen, int32_t width,
    int32_t height)
{
    for(int32_t horizon = 0; horizon < 12; horizon++) {
        int32_t left = horizon * width / 12;
        int32_t right = (horizon + 1) * width / 12;
        int32_t tall = 13 + (horizon * 23 + 7) % 24;
        lv_obj_t *shape = lv_obj_create(screen);
        if(shape == NULL) {
            return false;
        }

        lv_obj_set_pos(shape, left, height - tall);
        lv_obj_set_size(shape, right - left + 1, tall);
        lv_obj_set_style_pad_all(shape, 0, LV_PART_MAIN);
        lv_obj_set_style_border_width(shape, 0, LV_PART_MAIN);
        lv_obj_set_style_shadow_width(shape, 0, LV_PART_MAIN);
        lv_obj_set_style_radius(shape, 0, LV_PART_MAIN);
        lv_obj_set_style_bg_color(shape, lv_color_hex(0x121B31u), LV_PART_MAIN);
        lv_obj_remove_flag(shape, LV_OBJ_FLAG_SCROLLABLE);
    }

    return true;
}

/// @brief Create every rocket object once, initially hidden from LVGL.
static bool build_rockets(lv_obj_t *screen)
{
    for(uint8_t index = 0u; index < KCT_COLORWORKS_MAX_ROCKETS;
        index++) {
        kct_colorworks_rocket_view *rocket = &view.rockets[index];
        rocket->trail = make_dot(screen, 3, 0x526A8Au);
        rocket->glow = make_dot(screen, 11, 0xFFCF65u);
        rocket->head = make_dot(screen, 5, 0xFFFFFFu);
        if(rocket->trail == NULL || rocket->glow == NULL ||
           rocket->head == NULL) {
            return false;
        }

        lv_obj_set_size(rocket->trail, 3, 18);
        lv_obj_add_flag(rocket->trail, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(rocket->glow, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(rocket->head, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_bg_opa(rocket->glow, 110, LV_PART_MAIN);
        for(uint8_t spark = 0u; spark < KCT_COLORWORKS_SPARKS;
            spark++) {
            rocket->sparks[spark] = make_dot(screen,
                4 + (int32_t)(spark % 3u), colours[spark % 8u]);
            if(rocket->sparks[spark] == NULL) {
                return false;
            }
            lv_obj_add_flag(rocket->sparks[spark], LV_OBJ_FLAG_HIDDEN);
        }
    }

    return true;
}

/// @brief Create the two permanently visible counters above the sky.
static bool build_header(lv_obj_t *screen, int32_t width)
{
    lv_obj_t *heading = lv_label_create(screen);
    view.salvo_label = lv_label_create(screen);
    view.fps_label = lv_label_create(screen);

    if(heading == NULL || view.salvo_label == NULL ||
       view.fps_label == NULL) {
        return false;
    }

    lv_label_set_text(heading, "ColorWorks");
    lv_label_set_text(view.salvo_label, "Rockets 2");
    lv_label_set_text(view.fps_label, "Refresh 0");
    lv_obj_set_style_text_color(heading,
        lv_color_hex(0xB5C5E6u), LV_PART_MAIN);
    lv_obj_set_style_text_color(view.salvo_label,
        lv_color_hex(0xFFCA68u), LV_PART_MAIN);
    lv_obj_set_style_text_color(view.fps_label,
        lv_color_hex(0x77F0DAu), LV_PART_MAIN);

    // Small screens need the corners most; omit the central heading there.
    if(width >= 400) {
        lv_obj_align(heading, LV_ALIGN_TOP_MID, 0, 7);
    } else {
        lv_obj_add_flag(heading, LV_OBJ_FLAG_HIDDEN);
    }

    lv_obj_align(view.salvo_label, LV_ALIGN_TOP_LEFT, 9, 7);
    lv_obj_align(view.fps_label, LV_ALIGN_TOP_RIGHT, -9, 7);

    return true;
}

/// @brief Make the night scene in layer order: sky, rockets, then counters.
static bool build_screen(void)
{
    int32_t width = lv_display_get_horizontal_resolution(
        graphics.lvgl_display);
    int32_t height = lv_display_get_vertical_resolution(
        graphics.lvgl_display);
    int64_t now_milliseconds = esp_timer_get_time() / 1000;

    if(!kct_colorworks_animation_initialize(&view.animation,
        width, height, now_milliseconds)) {
        printf("Colorworks needs a display of at least 240 x 180.\n");
        return false;
    }

    lv_obj_t *screen = lv_screen_active();
    lv_obj_set_style_bg_color(screen,
        lv_color_hex(0x080F22u), LV_PART_MAIN);
    lv_obj_set_style_pad_all(screen, 0, LV_PART_MAIN);
    lv_obj_remove_flag(screen, LV_OBJ_FLAG_SCROLLABLE);

    if(!build_stars(screen, width, height) ||
       !build_horizon(screen, width, height) ||
       !build_rockets(screen) || !build_header(screen, width)) {
        return false;
    }

    view.fps_window_milliseconds = now_milliseconds;
    view.last_animation_milliseconds = now_milliseconds - 34;

    return true;
}

/// @brief Count only completed LVGL refreshes that actually painted pixels.
/// @note A redraw can flush several strips; it is still a single frame.
static void display_event(lv_event_t *event)
{
    lv_event_code_t code = lv_event_get_code(event);
    if(code == LV_EVENT_REFR_START) {
        view.drawn_in_refresh = false;
    } else if(code == LV_EVENT_RENDER_START) {
        view.drawn_in_refresh = true;
    } else if(code == LV_EVENT_REFR_READY && view.drawn_in_refresh) {
        if(view.completed_frames < UINT32_MAX) {
            view.completed_frames++;
        }
        view.drawn_in_refresh = false;
    }
}

/// @brief Refresh the FPS label every second, not on every timer tick.
static void sample_frames(int64_t now_milliseconds)
{
    int64_t elapsed = now_milliseconds - view.fps_window_milliseconds;
    if(elapsed < 1000) {
        return;
    }

    uint32_t fps = (view.completed_frames *
        1000u / (uint32_t)elapsed);
    if(fps != view.displayed_fps) {
        char message[24];
        snprintf(message, sizeof(message), "Refresh %lu", (unsigned long)fps);
        lv_label_set_text(view.fps_label, message);
        view.displayed_fps = fps;
    }

    view.completed_frames = 0u;
    view.fps_window_milliseconds = now_milliseconds;
}

/// @brief Hide a previous animation phase before showing the next one.
static void change_phase(kct_colorworks_rocket_view *rocket,
    kct_colorworks_phase phase)
{
    if(phase == rocket->last_phase) {
        return;
    }

    if(phase == KCT_COLORWORKS_FLIGHT) {
        lv_obj_remove_flag(rocket->trail, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(rocket->glow, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(rocket->head, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(rocket->trail, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(rocket->glow, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(rocket->head, LV_OBJ_FLAG_HIDDEN);
    }

    for(uint8_t index = 0u; index < KCT_COLORWORKS_SPARKS; index++) {
        if(phase == KCT_COLORWORKS_EXPLOSION) {
            lv_obj_remove_flag(rocket->sparks[index], LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(rocket->sparks[index], LV_OBJ_FLAG_HIDDEN);
        }
    }

    rocket->last_phase = phase;
}

/// @brief Update colours only when a new rocket salvo is prepared.
static void colour_new_salvo(void)
{
    char message[24];
    snprintf(message, sizeof(message), "Rockets %u",
        (unsigned int)view.animation.last_salvo_count);
    lv_label_set_text(view.salvo_label, message);

    for(uint8_t index = 0u; index < view.animation.last_salvo_count; index++) {
        kct_colorworks_rocket_view *rocket = &view.rockets[index];
        uint8_t base = view.animation.rockets[index].palette;
        lv_obj_set_style_bg_color(rocket->glow,
            lv_color_hex(colours[base]), LV_PART_MAIN);
        lv_obj_set_style_bg_color(rocket->head,
            lv_color_hex(colours[base]), LV_PART_MAIN);

        for(uint8_t spark = 0u; spark < KCT_COLORWORKS_SPARKS; spark++) {
            uint8_t choice = (uint8_t)((base + spark / 2u) % 8u);
            lv_obj_set_style_bg_color(rocket->sparks[spark],
                lv_color_hex(colours[choice]), LV_PART_MAIN);
        }
    }
}

/// @brief Move one rocket and its fragments using the model's time sample.
static void render_rocket(uint8_t index, int64_t now_milliseconds)
{
    kct_colorworks_rocket_view *rocket = &view.rockets[index];
    kct_colorworks_sample sample = kct_colorworks_animation_rocket(
        &view.animation, index, now_milliseconds);
    change_phase(rocket, sample.phase);

    if(sample.phase == KCT_COLORWORKS_FLIGHT) {
        lv_obj_set_pos(rocket->head, sample.x - 2, sample.y - 2);
        lv_obj_set_pos(rocket->glow, sample.x - 5, sample.y - 5);
        lv_obj_set_pos(rocket->trail, sample.x - 1, sample.y + 5);
    } else if(sample.phase == KCT_COLORWORKS_EXPLOSION) {
        kct_colorworks_explosion_frame frame =
            kct_colorworks_animation_explosion(&view.animation,
                index, now_milliseconds);
        for(uint8_t spark = 0u; spark < KCT_COLORWORKS_SPARKS;
            spark++) {
            kct_colorworks_sample point = kct_colorworks_animation_spark(
                &frame, spark);
            lv_obj_set_pos(rocket->sparks[spark], point.x - 2,
                point.y - 2);
            lv_obj_set_style_bg_opa(rocket->sparks[spark],
                point.opacity, LV_PART_MAIN);
        }
    }

}

/// @brief Advance the scene at no more than about 30 animation steps/s.
static void update_animation(int64_t now_milliseconds)
{
    if(kct_colorworks_animation_step(&view.animation, now_milliseconds)) {
        colour_new_salvo();
        printf("Colorworks: %u rockets launched.\n",
            (unsigned int)view.animation.last_salvo_count);
    }

    if(now_milliseconds - view.last_animation_milliseconds < 33) {
        return;
    }

    view.last_animation_milliseconds = now_milliseconds;
    for(uint8_t index = 0u; index < KCT_COLORWORKS_MAX_ROCKETS;
        index++) {
        render_rocket(index, now_milliseconds);
    }
}

/// @brief Initialise the hardware once and keep LVGL on the main task.
void app_main(void)
{
    esp_err_t result = kct_device_session_initialize(&device, false);
    if(result != ESP_OK) {
        printf("Colorworks hardware setup failed: %s\n",
            esp_err_to_name(result));
        kct_device_session_deinitialize(&device);
        return;
    }

    result = kct_lvgl_system_initialize_touch_display(&graphics,
        &device.touch_display);
    if(result != ESP_OK) {
        printf("Colorworks LVGL setup failed: %s\n",
            esp_err_to_name(result));
        kct_device_session_deinitialize(&device);
        return;
    }

    lv_display_add_event_cb(graphics.lvgl_display, display_event,
        LV_EVENT_REFR_START, NULL);
    lv_display_add_event_cb(graphics.lvgl_display, display_event,
        LV_EVENT_RENDER_START, NULL);
    lv_display_add_event_cb(graphics.lvgl_display, display_event,
        LV_EVENT_REFR_READY, NULL);

    if(!build_screen()) {
        printf("Unable to create Colorworks scene.\n");
        kct_lvgl_system_deinitialize(&graphics);
        kct_device_session_deinitialize(&device);
        return;
    }

    // The simulator runs continuously with a two-second salvo interval.
    // Varying counts are intentional: 2, 4, 6 and 8, then repeat.
    bool stack_reported = false;
    while(true) {
        uint32_t next_delay_milliseconds = 10u;
        result = kct_lvgl_system_process(&graphics, &next_delay_milliseconds);
        if(result != ESP_OK) {
            printf("Colorworks LVGL error: %s\n", esp_err_to_name(result));
            break;
        }
        int64_t now_milliseconds = esp_timer_get_time() / 1000;
        update_animation(now_milliseconds);
        sample_frames(now_milliseconds);
        if(!stack_reported && view.animation.salvo_number >= 2u) {
            unsigned long remaining =
                (unsigned long)uxTaskGetStackHighWaterMark(NULL);
            printf("Colorworks main task free stack: %lu bytes\n",
                remaining);
            if(remaining < 2048u) {
                printf("WARNING: increase the main task stack size.\n");
            }
            stack_reported = true;
        }
        TickType_t ticks = pdMS_TO_TICKS(next_delay_milliseconds);
        vTaskDelay(ticks > 0u ? ticks : 1u);
    }

    // LVGL borrows the display from the session. Release LVGL first.
    kct_lvgl_system_deinitialize(&graphics);
    kct_device_session_deinitialize(&device);
}

// End of file.
