///
/// @file main.c
///
/// @brief Show simulated joint motion using mechanical box sections.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#include "kct_device_session.h"
#include "kct_lvgl_system.h"
#include "kct_motion_control.h"

#include "motion_visual_sample.h"
#include "motion_wrist_illustration.h"

// All mutable application state belongs to this one context. The GUI task
// creates and releases it; the worker only accesses the motion controller,
// atomic controls, queue and completion semaphore. LVGL owns its objects,
// but retains pointers into the point arrays, so the context remains alive
// until LVGL has been shut down. No mutable file-scope globals are needed.
typedef struct {
    kct_device_session device;
    kct_lvgl_system graphics;
    kct_motion_control motion;
    QueueHandle_t reading_queue;
    SemaphoreHandle_t worker_done;
    atomic_bool stop_requested;
    atomic_uint step_speed_requested;
    bool restart_requested;

    // TOP shows side-to-side movement; SIDE shows upward/downward motion.
    // LVGL line points must outlive the objects that reference them.
    lv_obj_t *side_lines[KCT_MOTION_BOX_SEGMENT_COUNT];
    lv_point_precise_t side_points[KCT_MOTION_BOX_SEGMENT_COUNT][2];
    lv_obj_t *top_lines[KCT_MOTION_BOX_SEGMENT_COUNT];
    lv_point_precise_t top_points[KCT_MOTION_BOX_SEGMENT_COUNT][2];
    lv_point_precise_t side_support_points
        [KCT_MOTION_BOX_SEGMENT_COUNT][2];
    lv_point_precise_t top_support_points
        [KCT_MOTION_BOX_SEGMENT_COUNT][2];
    lv_obj_t *position_track;
    lv_obj_t *position_fill;
    int32_t bar_half_width;
    int32_t bar_mid_x;
    int32_t bar_y;
    int32_t side_wrist_x;
    int32_t side_wrist_y;
    int32_t top_wrist_x;
    int32_t top_wrist_y;
    int32_t wrist_scale;
    bool compact_screen;
    lv_obj_t *position_label;
    lv_obj_t *direction_label;
    lv_obj_t *seconds_label;
    lv_obj_t *status_label;
    lv_obj_t *speed_button_label;
} kct_motion_test_context;

/// @brief This callback only simulates a command; no GPIO is driven.
/// @note Avoid printing every 20 ms: serial output can cause late ticks.
static esp_err_t simulated_move(size_t joint, int32_t millidegrees)
{
    (void)joint;
    (void)millidegrees;
    return ESP_OK;
}

/// @brief Simulated drive enable is safe; it supplies no real motor power.
static esp_err_t simulated_enable(void)
{
    return ESP_OK;
}

/// @brief Simulated drive disable is safe; no motor output is connected.
static esp_err_t simulated_disable(void)
{
    return ESP_OK;
}

/// @brief Replace a queued reading if LVGL has not drawn the old one yet.
/// @details Dropping stale visual readings never drops control updates.
static void publish_reading(kct_motion_test_context *context,
    const kct_motion_visual_sample *reading)
{
    if(xQueueSend(context->reading_queue, reading, 0u) != pdTRUE) {
        kct_motion_visual_sample discarded = {0};
        (void)xQueueReceive(context->reading_queue, &discarded, 0u);
        (void)xQueueSend(context->reading_queue, reading, 0u);
    }
}

/// @brief Own and update the simulated controller independently of LVGL.
/// @details Move the sideways joint 0 -> +30.6 -> -30.6 degrees,
/// then the up/down joint 0 -> -30.6 -> +30.6 degrees. Every position
/// change is exactly one 1.8-degree step; the user selects the rate.
/// The 20 ms control tick is independent of
/// display rendering and satisfies the controller's 100 ms watchdog.
static void motion_worker(void *parameter)
{
    kct_motion_test_context *context = parameter;
    // These are two independent axes of the same simulated wrist.
    // Index zero bends sideways as seen from above; index one bends
    // up and down as seen from the side. Both begin at zero degrees.
    static const kct_motion_joint_configuration joints[2] = {
        {
            .name = "wrist sideways",
            .part = KCT_MOTION_PART_WRIST,
            .side = KCT_MOTION_SIDE_LEFT,
            .location = KCT_MOTION_JOINT_WRIST,
            .minimum_millidegrees = -45000,
            .maximum_millidegrees = 45000,
            .maximum_speed_millidegrees_per_second = 90000,
            .maximum_acceleration_millidegrees_per_second_squared = 400000,
            .permitted_tracking_error_millidegrees = 0
        },
        {
            .name = "wrist up down",
            .part = KCT_MOTION_PART_WRIST,
            .side = KCT_MOTION_SIDE_LEFT,
            .location = KCT_MOTION_JOINT_WRIST,
            .minimum_millidegrees = -45000,
            .maximum_millidegrees = 45000,
            .maximum_speed_millidegrees_per_second = 90000,
            .maximum_acceleration_millidegrees_per_second_squared = 400000,
            .permitted_tracking_error_millidegrees = 0
        }
    };
    // A new worker owns fresh sampling history for every RESTART press.
    // Keeping this on the worker stack prevents elapsed time and direction
    // leaking from the preceding run into the next one.
    kct_motion_visual_sampler sampler = {0};
    const int32_t initial_millidegrees[2] = {0, 0};
    esp_err_t result = kct_motion_control_initialize_with_queue_capacity(
        &context->motion, joints, 2u, simulated_move, simulated_enable,
        simulated_disable, KCT_MOTION_VISUAL_STAGE_COUNT);

    if(result == ESP_OK) {
        result = kct_motion_control_set_current_pose(&context->motion,
            initial_millidegrees, 2u);
    }
    if(result == ESP_OK) {
        result = kct_motion_control_arm(&context->motion);
    }
    // All four legs are queued as exact integer step counts. The
    // step API plans relative to the preceding destination, so idle
    // joints retain their last requested position.
    // The queue is explicitly sized for all demonstration stages.
    if(result == ESP_OK) {
        result = kct_motion_control_set_step_speed(&context->motion,
            atomic_load(&context->step_speed_requested));
    }
    // For the first two moves, the top-view axis advances +17 and
    // then -34 steps. The side axis then goes -17 and +34 steps.
    // Each step is 1.8 degrees, including on the reverse legs.
    // The old smooth trajectory API remains available to other clients.
    // move_joint_steps() copies the latest planned pose, so the
    // non-moving axis holds its position throughout each stage.
    for(size_t phase = 0u;
        phase < KCT_MOTION_VISUAL_STAGE_COUNT && result == ESP_OK;
        phase++) {
        size_t axis = 0u;
        int32_t signed_steps = 0;
        if(!kct_motion_visual_stage_steps(
            (kct_motion_visual_phase)phase, &axis, &signed_steps)) {
            result = ESP_ERR_INVALID_ARG;
            break;
        }
        result = kct_motion_control_move_joint_steps(&context->motion, axis,
            signed_steps);
    }

    if(result == ESP_OK) {
        TickType_t last_tick = xTaskGetTickCount();
        uint32_t last_logged_second = UINT32_MAX;
        while(!atomic_load(&context->stop_requested)) {
            // Change speed safely in the worker, never in the LVGL
            // callback. The next discrete step uses the new interval.
            uint32_t speed = atomic_load(&context->step_speed_requested);
            if(speed != context->motion.step_rate_steps_per_second) {
                result = kct_motion_control_set_step_speed(&context->motion,
                    speed);
                if(result != ESP_OK) {
                    break;
                }
            }
            uint32_t now_milliseconds = (uint32_t)(esp_timer_get_time() / 1000);
            result = kct_motion_control_update(&context->motion, now_milliseconds);
            if(result != ESP_OK) {
                break;
            }

            int32_t position_millidegrees[2] = {0, 0};
            result = kct_motion_control_get_pose(&context->motion,
                position_millidegrees, 2u);
            if(result != ESP_OK) {
                break;
            }
            bool finished = kct_motion_control_get_state(&context->motion) ==
                KCT_MOTION_STATE_READY && context->motion.queue_count == 0u;
            // After update(), queue_count is 3, 2, 1 or 0 as each
            // stage becomes active. This reflects actual controller
            // progress rather than assuming ideal wall-clock timing.
            size_t phase_index = KCT_MOTION_VISUAL_STAGE_COUNT - 1u -
                context->motion.queue_count;
            kct_motion_visual_phase phase =
                (kct_motion_visual_phase)phase_index;
            kct_motion_visual_sample reading = {0};
            if(kct_motion_visual_sample_next(&sampler, now_milliseconds,
                position_millidegrees[0],
                position_millidegrees[1],
                phase, finished, &reading)) {
                publish_reading(context, &reading);
                // Only log once per second; the display itself can
                // update on every step without serial output delays.
                if(reading.elapsed_seconds != last_logged_second) {
                    printf("Wrist: %lu s, top %ld, side %ld mdeg\n",
                        (unsigned long)reading.elapsed_seconds,
                        (long)reading.top_millidegrees,
                        (long)reading.side_millidegrees);
                    last_logged_second = reading.elapsed_seconds;
                }
            }
            if(finished) {
                break;
            }
            vTaskDelayUntil(&last_tick, pdMS_TO_TICKS(20u));
        }
    }

    // The UI remains on screen after the sequence. On failure publish
    // a final fault status so the user does not see a frozen 'Moving'.
    if(result != ESP_OK) {
        kct_motion_visual_sample failure = {
            .top_millidegrees = context->motion.current_millidegrees[0],
            .side_millidegrees = context->motion.current_millidegrees[1],
            .phase = sampler.previous_phase,
            .elapsed_seconds = sampler.last_second,
            .finished = true,
            .failed = true
        };
        failure.position_millidegrees = failure.phase <=
            KCT_MOTION_VISUAL_TOP_NEGATIVE ?
            failure.top_millidegrees : failure.side_millidegrees;
        publish_reading(context, &failure);
        printf("Motion simulation error: %s\n", esp_err_to_name(result));
    }
    if(context->motion.state != KCT_MOTION_STATE_UNINITIALISED) {
        esp_err_t release = kct_motion_control_deinitialize(&context->motion);
        if(release != ESP_OK) {
            printf("Motion shutdown error: %s\n",
                esp_err_to_name(release));
        }
    }
    // All queue writes are complete before signalling the GUI task.
    xSemaphoreGive(context->worker_done);
    vTaskDelete(NULL);
}

/// @brief Register a restart request without blocking inside LVGL.
/// @details The GUI loop performs the stop, join and restart in order;
/// the callback never operates on motion state or creates a task.
static void restart_pressed(lv_event_t *event)
{
    kct_motion_test_context *context = lv_event_get_user_data(event);
    context->restart_requested = true;
}

/// @brief Cycle between clearly labelled step speeds on a touch press.
/// @details Updates are atomic; the worker applies the selected speed
/// without concurrent access to the motion controller itself.
static void speed_pressed(lv_event_t *event)
{
    kct_motion_test_context *context = lv_event_get_user_data(event);
    uint32_t speed = atomic_load(&context->step_speed_requested);
    uint32_t next = speed == 1u ? 2u :
        speed == 2u ? 5u : speed == 5u ? 10u : 1u;
    atomic_store(&context->step_speed_requested, next);
    char text[24];
    snprintf(text, sizeof(text), "SPEED %lu/s",
        (unsigned long)next);
    lv_label_set_text(context->speed_button_label, text);
}

/// @brief Start a new motion task after the previous one has stopped.
/// @return True when FreeRTOS accepted the new worker task.
static bool start_motion_worker(kct_motion_test_context *context)
{
    atomic_store(&context->stop_requested, false);
    if(xTaskCreate(motion_worker, "kct_motion_sim", 4096u,
        context, 5u, NULL) != pdPASS) {
        printf("Unable to start the simulated motion task.\n");
        return false;
    }
    return true;
}

/// @brief Make a rounded rectangular LVGL object without a border.
/// @note These are graphical shapes, not touch controls.
static void style_shape(lv_obj_t *shape, uint32_t colour,
    int32_t radius)
{
    lv_obj_set_style_bg_color(shape, lv_color_hex(colour), LV_PART_MAIN);
    lv_obj_set_style_border_width(shape, 0, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(shape, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(shape, radius, LV_PART_MAIN);
    lv_obj_remove_flag(shape, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(shape, LV_OBJ_FLAG_CLICKABLE);
}

/// @brief Create a square-ended stroke along one mechanical box edge.
/// @details LVGL reads the two points at render time. The supplied array
/// must therefore outlive the object and must not be stack-allocated.
static lv_obj_t *make_stroke(lv_obj_t *screen, int32_t width,
    uint32_t colour, lv_point_precise_t points[2])
{
    lv_obj_t *line = lv_line_create(screen);
    if(line != NULL) {
        lv_obj_set_pos(line, 0, 0);
        lv_obj_set_style_line_width(line, width, LV_PART_MAIN);
        lv_obj_set_style_line_color(line, lv_color_hex(colour),
            LV_PART_MAIN);
        lv_obj_set_style_line_rounded(line, false, LV_PART_MAIN);
        lv_line_set_points(line, points, 2u);
        lv_obj_remove_flag(line, LV_OBJ_FLAG_CLICKABLE);
    }
    return line;
}

/// @brief Copy projected box-section strokes to persistent LVGL points.
/// @details The same conversion is used when creating fixed members and
/// when moving the ends of the two articulated members each second.
static void copy_box_points(
    const kct_motion_wrist_stroke strokes[KCT_MOTION_BOX_SEGMENT_COUNT],
    lv_point_precise_t points[KCT_MOTION_BOX_SEGMENT_COUNT][2])
{
    for(size_t index = 0u; index < KCT_MOTION_BOX_SEGMENT_COUNT;
        index++) {
        points[index][0].x = strokes[index].start.x;
        points[index][0].y = strokes[index].start.y;
        points[index][1].x = strokes[index].end.x;
        points[index][1].y = strokes[index].end.y;
    }
}

/// @brief Construct one fixed or moving rectangular mechanical member.
/// @details Outline edges are three pixels wide, with a thinner central
/// reference line. Fixed sections are muted steel; moving ones are blue.
/// Objects are created only once, not during the one-second refresh.
static bool create_box_section(kct_motion_test_context *context,
    lv_obj_t *screen, bool top_view,
    bool fixed_section, int32_t pivot_x, int32_t pivot_y,
    lv_point_precise_t points[KCT_MOTION_BOX_SEGMENT_COUNT][2],
    lv_obj_t *lines[KCT_MOTION_BOX_SEGMENT_COUNT])
{
    kct_motion_wrist_stroke strokes[KCT_MOTION_BOX_SEGMENT_COUNT];
    bool projected = fixed_section ?
        kct_motion_wrist_project_support(top_view, pivot_x,
            pivot_y, context->wrist_scale, strokes) :
        kct_motion_wrist_project_box(top_view, 0, pivot_x,
            pivot_y, context->wrist_scale, strokes);
    if(!projected) {
        return false;
    }
    copy_box_points(strokes, points);

    for(size_t index = 0u; index < KCT_MOTION_BOX_SEGMENT_COUNT;
        index++) {
        bool centre = index == KCT_MOTION_BOX_CENTRE_LINE;
        int32_t line_width = centre ? 2 : 3;
        uint32_t colour = fixed_section ?
            (centre ? 0x4F6E8Cu : 0x8298B0u) :
            (centre ? 0x2361A5u : 0x59C8F2u);
        lines[index] = make_stroke(screen, line_width, colour,
            points[index]);
        if(lines[index] == NULL) {
            return false;
        }
    }
    return true;
}

/// @brief Position each edge of a moving box at the simulated angle.
/// @note This operation updates existing lines and performs no allocation.
static void draw_box_view(kct_motion_test_context *context,
    bool top_view, int32_t millidegrees,
    int32_t pivot_x, int32_t pivot_y,
    lv_point_precise_t points[KCT_MOTION_BOX_SEGMENT_COUNT][2],
    lv_obj_t *lines[KCT_MOTION_BOX_SEGMENT_COUNT])
{
    kct_motion_wrist_stroke strokes[KCT_MOTION_BOX_SEGMENT_COUNT];
    if(!kct_motion_wrist_project_box(top_view, millidegrees, pivot_x,
        pivot_y, context->wrist_scale, strokes)) {
        return;
    }
    copy_box_points(strokes, points);
    for(size_t index = 0u; index < KCT_MOTION_BOX_SEGMENT_COUNT;
        index++) {
        lv_line_set_points(lines[index], points[index], 2u);
    }
}

/// @brief Refresh both viewpoints using their independent joint angles.
/// @details TOP only moves during sideways stages, SIDE only during
/// vertical stages. The inactive box retains its last commanded angle.
static void draw_wrist(kct_motion_test_context *context,
    int32_t top_millidegrees, int32_t side_millidegrees)
{
    draw_box_view(context, true, top_millidegrees,
        context->top_wrist_x, context->top_wrist_y,
        context->top_points, context->top_lines);
    draw_box_view(context, false, side_millidegrees,
        context->side_wrist_x, context->side_wrist_y,
        context->side_points, context->side_lines);
}

/// @brief Show signed position on a flat blue line, with zero centred.
/// @details Positive angles fill right of centre; negative angles fill
/// left of centre. The track stays level for both directions.
static void draw_position_bar(kct_motion_test_context *context,
    int32_t millidegrees)
{
    int32_t offset = kct_motion_wrist_bar_offset(millidegrees,
        context->bar_half_width);
    int32_t start_x = offset < 0 ?
        context->bar_mid_x + offset : context->bar_mid_x;
    int32_t length = offset < 0 ? -offset : offset;
    // A one-pixel neutral centre is visible at zero degrees.
    lv_obj_set_pos(context->position_fill, start_x, context->bar_y - 2);
    lv_obj_set_size(context->position_fill, length > 0 ? length : 1, 5);
}

/// @brief Create top and side box views, position bar and status fields.
/// @note LVGL owns the screen; the FreeRTOS motion worker never edits it.
static bool build_screen(kct_motion_test_context *context)
{
    int32_t width = lv_display_get_horizontal_resolution(
        context->graphics.lvgl_display);
    int32_t height = lv_display_get_vertical_resolution(
        context->graphics.lvgl_display);
    if(width < 240 || height < 180) {
        printf("Motion LVGL test needs at least 240 x 180 pixels.\n");
        return false;
    }

    context->compact_screen = width < 400;
    context->top_wrist_x = width / 3;
    context->side_wrist_x = (2 * width) / 3;
    context->side_wrist_y = (height - 100) / 2 + 26;
    context->top_wrist_y = context->side_wrist_y;
    context->wrist_scale = height < 200 ? 68 : 88;
    if(width < 320) {
        context->wrist_scale -= 4;
    }
    context->bar_half_width = (width - 50) / 2;
    if(context->bar_half_width > 175) {
        context->bar_half_width = 175;
    }
    context->bar_mid_x = width / 2;
    context->bar_y = height - 39;

    lv_obj_t *screen = lv_screen_active();
    lv_obj_set_style_bg_color(screen, lv_color_hex(0x0B1427u),
        LV_PART_MAIN);
    lv_obj_set_style_pad_all(screen, 0, LV_PART_MAIN);
    lv_obj_remove_flag(screen, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *joint_label = lv_label_create(screen);
    lv_obj_t *restart_button = lv_button_create(screen);
    lv_obj_t *speed_button = lv_button_create(screen);
    lv_obj_t *restart_text = NULL;
    if(restart_button != NULL) {
        restart_text = lv_label_create(restart_button);
    }
    if(speed_button != NULL) {
        context->speed_button_label = lv_label_create(speed_button);
    }
    context->position_label = lv_label_create(screen);
    context->direction_label = lv_label_create(screen);
    context->seconds_label = lv_label_create(screen);
    context->status_label = lv_label_create(screen);
    if(joint_label == NULL || restart_button == NULL ||
        restart_text == NULL || speed_button == NULL ||
        context->speed_button_label == NULL ||
        context->position_label == NULL ||
        context->direction_label == NULL || context->seconds_label == NULL ||
        context->status_label == NULL) {
        return false;
    }

    // Keep RESTART in the bottom-right corner, including small displays.
    // The touch callback merely requests a safe worker reset.
    lv_obj_set_size(restart_button, 86, 24);
    lv_obj_align(restart_button, LV_ALIGN_BOTTOM_RIGHT, -6, -4);
    lv_obj_set_style_bg_color(restart_button,
        lv_color_hex(0x179447u), LV_PART_MAIN);
    lv_obj_set_style_radius(restart_button, 5, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(restart_button, 0, LV_PART_MAIN);
    lv_label_set_text(restart_text, "RESTART");
    lv_obj_set_style_text_color(restart_text,
        lv_color_hex(0xFFFFFFu), LV_PART_MAIN);
    lv_obj_center(restart_text);
    lv_obj_add_event_cb(restart_button, restart_pressed,
        LV_EVENT_CLICKED, context);
    // Tap SPEED to cycle through 1, 2, 5 and 10 full steps per second.
    // Keep both controls reachable on the smallest supported display.
    lv_obj_set_size(speed_button, 112, 24);
    lv_obj_align(speed_button, LV_ALIGN_BOTTOM_LEFT, 6, -4);
    lv_obj_set_style_bg_color(speed_button,
        lv_color_hex(0x285B9Eu), LV_PART_MAIN);
    lv_obj_set_style_radius(speed_button, 5, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(speed_button, 0, LV_PART_MAIN);
    lv_label_set_text(context->speed_button_label, "SPEED 2/s");
    lv_obj_set_style_text_color(context->speed_button_label,
        lv_color_hex(0xFFFFFFu), LV_PART_MAIN);
    lv_obj_center(context->speed_button_label);
    lv_obj_add_event_cb(speed_button, speed_pressed,
        LV_EVENT_CLICKED, context);

    // The top view demonstrates sideways movement and the side view
    // demonstrates upward/downward movement. Their box angles are
    // independent, even though both represent the same wrist.
    // Place the stationary boxes first, underneath the moving sections.
    // LVGL borrows each array from the long-lived context.
    lv_obj_t *top_fixed[KCT_MOTION_BOX_SEGMENT_COUNT] = {0};
    lv_obj_t *side_fixed[KCT_MOTION_BOX_SEGMENT_COUNT] = {0};
    if(!create_box_section(context, screen, true, true, context->top_wrist_x,
        context->top_wrist_y, context->top_support_points, top_fixed) ||
        !create_box_section(context, screen, false, true, context->side_wrist_x,
        context->side_wrist_y, context->side_support_points, side_fixed) ||
        !create_box_section(context, screen, true, false, context->top_wrist_x,
        context->top_wrist_y, context->top_points, context->top_lines) ||
        !create_box_section(context, screen, false, false,
        context->side_wrist_x,
        context->side_wrist_y, context->side_points, context->side_lines)) {
        return false;
    }
    draw_wrist(context, 0.0f, 0.0f);

    // Both pivots remain red, clearly marking the rotation axis between
    // the two rectangular sections rather than any anatomical features.
    lv_obj_t *top_pivot = lv_obj_create(screen);
    lv_obj_t *side_pivot = lv_obj_create(screen);
    if(top_pivot == NULL || side_pivot == NULL) {
        return false;
    }
    lv_obj_set_size(side_pivot, 10, 10);
    lv_obj_set_pos(side_pivot, context->side_wrist_x - 5,
        context->side_wrist_y - 5);
    style_shape(side_pivot, 0xD62839u, LV_RADIUS_CIRCLE);
    lv_obj_set_size(top_pivot, 10, 10);
    lv_obj_set_pos(top_pivot, context->top_wrist_x - 5,
        context->top_wrist_y - 5);
    style_shape(top_pivot, 0xD62839u, LV_RADIUS_CIRCLE);

    // The old blue arc is deliberately replaced by a horizontal track,
    // its active segment and a centre tick. The active segment is blue
    // regardless of direction, rather than forming a curved indicator.
    context->position_track = lv_obj_create(screen);
    context->position_fill = lv_obj_create(screen);
    lv_obj_t *zero_tick = lv_obj_create(screen);
    if(context->position_track == NULL || context->position_fill == NULL ||
        zero_tick == NULL) {
        return false;
    }
    lv_obj_set_size(context->position_track, 2 * context->bar_half_width, 2);
    lv_obj_set_pos(context->position_track,
        context->bar_mid_x - context->bar_half_width,
        context->bar_y);
    style_shape(context->position_track, 0x264D82u, 2);
    style_shape(context->position_fill, 0x4DABFFu, 3);
    lv_obj_set_size(zero_tick, 2, 13);
    lv_obj_set_pos(zero_tick, context->bar_mid_x - 1, context->bar_y - 5);
    style_shape(zero_tick, 0xFFCA68u, 1);
    draw_position_bar(context, 0.0f);

    lv_obj_t *top_label = lv_label_create(screen);
    lv_obj_t *side_label = lv_label_create(screen);
    if(top_label == NULL || side_label == NULL) {
        return false;
    }
    lv_label_set_text(top_label, context->compact_screen ? "TOP" :
        "TOP: SIDEWAYS");
    lv_label_set_text(side_label, context->compact_screen ? "SIDE" :
        "SIDE: UP/DOWN");
    lv_obj_set_style_text_color(side_label,
        lv_color_hex(0xB8CCE8u), LV_PART_MAIN);
    lv_obj_set_style_text_color(top_label,
        lv_color_hex(0xB8CCE8u), LV_PART_MAIN);
    lv_obj_align(side_label, LV_ALIGN_TOP_MID,
        context->side_wrist_x - (width / 2), 31);
    lv_obj_align(top_label, LV_ALIGN_TOP_MID,
        context->top_wrist_x - (width / 2), 31);

    // Top and side labels are compact on smaller displays.
    lv_label_set_text(joint_label,
        context->compact_screen ? "JOINT: L WRIST" : "JOINT: LEFT WRIST");
    lv_label_set_text(context->direction_label,
        context->compact_screen ? "DIRECTION: 0" : "DIRECTION: STILL");
    lv_label_set_text(context->position_label, "+0.0 deg");
    lv_label_set_text(context->seconds_label, "Elapsed: 0 s");
    lv_label_set_text(context->status_label,
        context->compact_screen ? "MOVING" : "SIMULATED MOVEMENT");
    lv_obj_set_style_text_color(joint_label,
        lv_color_hex(0xF0F5FFu), LV_PART_MAIN);
    lv_obj_set_style_text_color(context->direction_label,
        lv_color_hex(0x5CE3C6u), LV_PART_MAIN);
    lv_obj_set_style_text_color(context->position_label,
        lv_color_hex(0xFFCA68u), LV_PART_MAIN);
    lv_obj_set_style_text_color(context->seconds_label,
        lv_color_hex(0xB8CCE8u), LV_PART_MAIN);
    lv_obj_set_style_text_color(context->status_label,
        lv_color_hex(0xB8CCE8u), LV_PART_MAIN);

    // DIRECTION is now on the top row, at the far right. Shorter text
    // is used on narrow screens so it cannot cover the JOINT label.
    lv_obj_align(joint_label, LV_ALIGN_TOP_LEFT, 8, 7);
    lv_obj_align(context->direction_label, LV_ALIGN_TOP_RIGHT, -8, 7);
    lv_obj_align(context->position_label, LV_ALIGN_BOTTOM_MID, 0, -79);
    lv_obj_align(context->seconds_label, LV_ALIGN_BOTTOM_MID, 0, -59);
    lv_obj_align(context->status_label, LV_ALIGN_TOP_LEFT, 8, height - 71);
    return true;
}

/// @brief Apply one received motion snapshot, once per simulated second.
/// @note All LVGL calls are made by app_main, never the motion worker.
static void draw_reading(kct_motion_test_context *context,
    const kct_motion_visual_sample *reading)
{
    char text[48];
    draw_wrist(context, reading->top_millidegrees,
        reading->side_millidegrees);
    draw_position_bar(context, reading->position_millidegrees);
    const char *view = reading->phase <=
        KCT_MOTION_VISUAL_TOP_NEGATIVE ? "TOP" : "SIDE";
    // The simulated joint origin is zero, and every demand is an exact
    // full step. Show the signed count as well as the familiar angle.
    int32_t angle = reading->position_millidegrees;
    int32_t magnitude = angle < 0 ? -angle : angle;
    int32_t completed = angle / KCT_MOTION_STEP_MILLIDEGREES;
    snprintf(text, sizeof(text), "%s %c%ld.%01ld deg (%ld st)", view,
        angle >= 0 ? '+' : '-', (long)(magnitude / 1000),
        (long)((magnitude % 1000) / 100), (long)completed);
    lv_label_set_text(context->position_label, text);

    const char *direction = context->compact_screen ? "0" : "STILL";
    if(reading->direction == KCT_MOTION_VISUAL_INCREASING) {
        direction = context->compact_screen ? "+" : "INCREASING (+)";
    } else if(reading->direction == KCT_MOTION_VISUAL_DECREASING) {
        direction = context->compact_screen ? "-" : "DECREASING (-)";
    }
    snprintf(text, sizeof(text), "DIRECTION: %s", direction);
    lv_label_set_text(context->direction_label, text);
    snprintf(text, sizeof(text), "Elapsed: %lu s",
        (unsigned long)reading->elapsed_seconds);
    lv_label_set_text(context->seconds_label, text);
    if(reading->failed) {
        lv_label_set_text(context->status_label,
            context->compact_screen ? "FAULT" : "SIMULATION FAULT");
    } else if(reading->finished) {
        lv_label_set_text(context->status_label,
            context->compact_screen ? "COMPLETE" : "MOVEMENT COMPLETE");
    } else {
        lv_label_set_text(context->status_label,
            reading->phase <= KCT_MOTION_VISUAL_TOP_NEGATIVE ?
            (context->compact_screen ? "TOP MOVING" : "SIDEWAYS MOVEMENT") :
            (context->compact_screen ? "SIDE MOVING" : "UP/DOWN MOVEMENT"));
    }
}

/// @brief Keep the display responsive while a separate task owns motion.
void app_main(void)
{
    // Allocate outside the main task stack: the fixed motion queue and
    // persistent LVGL vertices must survive while the worker is active.
    kct_motion_test_context *context = calloc(1u, sizeof(*context));
    if(context == NULL) {
        printf("Unable to allocate motion simulation state.\n");
        free(context);
        return;
    }
    atomic_init(&context->stop_requested, false);
    atomic_init(&context->step_speed_requested, 2u);

    esp_err_t result = kct_device_session_initialize(&context->device, false);
    if(result != ESP_OK) {
        printf("Motion display setup failed: %s\n",
            esp_err_to_name(result));
        kct_device_session_deinitialize(&context->device);
        free(context);
        return;
    }
    result = kct_lvgl_system_initialize_touch_display(&context->graphics,
        &context->device.touch_display);
    if(result != ESP_OK) {
        printf("Motion LVGL setup failed: %s\n",
            esp_err_to_name(result));
        kct_device_session_deinitialize(&context->device);
        free(context);
        return;
    }
    if(!build_screen(context)) {
        printf("Motion LVGL screen creation failed.\n");
        kct_lvgl_system_deinitialize(&context->graphics);
        kct_device_session_deinitialize(&context->device);
        free(context);
        return;
    }

    // The one-element queue ensures a slow display never delays the
    // controller. The semaphore allows safe shutdown after an LVGL error.
    context->reading_queue = xQueueCreate(1u,
        sizeof(kct_motion_visual_sample));
    context->worker_done = xSemaphoreCreateBinary();
    if(context->reading_queue == NULL || context->worker_done == NULL) {
        printf("Unable to allocate the motion display message queue.\n");
        if(context->reading_queue != NULL) {
            vQueueDelete(context->reading_queue);
        }
        if(context->worker_done != NULL) {
            vSemaphoreDelete(context->worker_done);
        }
        kct_lvgl_system_deinitialize(&context->graphics);
        kct_device_session_deinitialize(&context->device);
        free(context);
        return;
    }

    if(!start_motion_worker(context)) {
        vSemaphoreDelete(context->worker_done);
        vQueueDelete(context->reading_queue);
        kct_lvgl_system_deinitialize(&context->graphics);
        kct_device_session_deinitialize(&context->device);
        free(context);
        return;
    }

    // A completed worker remains joinable until the next restart or
    // shutdown. This also handles RESTART while the wrist is still moving.
    bool worker_active = true;
    while(true) {
        if(context->restart_requested) {
            context->restart_requested = false;
            atomic_store(&context->stop_requested, true);
            if(worker_active) {
                (void)xSemaphoreTake(context->worker_done, portMAX_DELAY);
                worker_active = false;
            }

            // Old samples may still be queued after the worker exits.
            // Clear them before drawing the new zero-angle reading.
            kct_motion_visual_sample old_reading = {0};
            while(xQueueReceive(context->reading_queue, &old_reading, 0u) ==
                pdTRUE) {
            }
            const kct_motion_visual_sample initial = {0};
            draw_reading(context, &initial);
            if(start_motion_worker(context)) {
                worker_active = true;
            } else {
                // Keep RESTART usable if task creation temporarily fails.
                const kct_motion_visual_sample failure = {
                    .failed = true
                };
                draw_reading(context, &failure);
            }
        }
        kct_motion_visual_sample reading = {0};
        // An old snapshot can be replaced, but the most recent completed
        // control position is always available without a mutex.
        if(xQueueReceive(context->reading_queue, &reading, 0u) == pdTRUE) {
            draw_reading(context, &reading);
        }
        uint32_t next_delay_milliseconds = 10u;
        result = kct_lvgl_system_process(&context->graphics, &next_delay_milliseconds);
        if(result != ESP_OK) {
            printf("Motion LVGL refresh failed: %s\n",
                esp_err_to_name(result));
            break;
        }
        TickType_t ticks = pdMS_TO_TICKS(next_delay_milliseconds);
        vTaskDelay(ticks > 0u ? ticks : 1u);
    }

    // Ask the worker to stop before deleting resources shared between
    // tasks. The worker never touches LVGL or the device session.
    atomic_store(&context->stop_requested, true);
    if(worker_active) {
        (void)xSemaphoreTake(context->worker_done, portMAX_DELAY);
    }
    vSemaphoreDelete(context->worker_done);
    vQueueDelete(context->reading_queue);
    kct_lvgl_system_deinitialize(&context->graphics);
    kct_device_session_deinitialize(&context->device);
    free(context);
}

// End of file.
