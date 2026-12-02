///
/// @file kct_touch_controllers_events.c
///
/// @brief Optional, allocation-free touch rotation and event processing.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include "kct_touch_controllers.h"

/// @brief Rotate coordinates without storing a transformed point array.
esp_err_t kct_touch_controllers_transform_point(
    kct_touch_controllers_point *point,
    uint16_t original_width,
    uint16_t original_height,
    uint8_t clockwise_quarter_turns)
{
    if(point == NULL || original_width == 0u || original_height == 0u ||
        clockwise_quarter_turns > 3u ||
        point->x_position >= original_width ||
        point->y_position >= original_height) {
        return ESP_ERR_INVALID_ARG;
    }

    uint16_t x = point->x_position;
    uint16_t y = point->y_position;
    switch(clockwise_quarter_turns) {
        case 1u:
            point->x_position = original_height - 1u - y;
            point->y_position = x;
            break;
        case 2u:
            point->x_position = original_width - 1u - x;
            point->y_position = original_height - 1u - y;
            break;
        case 3u:
            point->x_position = y;
            point->y_position = original_width - 1u - x;
            break;
        default:
            break;
    }

    return ESP_OK;
}

/// @brief Convert successive polls into a lightweight user-facing event.
esp_err_t kct_touch_controllers_get_event(
    kct_touch_controllers_event_state *state,
    const kct_touch_controllers_point *points,
    size_t count,
    kct_touch_controllers_event *event)
{
    if(state == NULL || event == NULL || (count != 0u && points == NULL)) {
        return ESP_ERR_INVALID_ARG;
    }

    *event = KCT_TOUCH_CONTROLLERS_EVENT_NONE;
    bool pressed = count > 0u && points[0].is_pressed;

    if(!pressed && state->previously_pressed) {
        *event = KCT_TOUCH_CONTROLLERS_EVENT_RELEASE;
    } else if(pressed && !state->previously_pressed) {
        *event = KCT_TOUCH_CONTROLLERS_EVENT_PRESS;
    } else if(pressed && state->previously_pressed) {
        if(state->previous.contact_identifier !=
            points[0].contact_identifier) {
            *event = KCT_TOUCH_CONTROLLERS_EVENT_PRESS;
        } else if(state->previous.x_position != points[0].x_position ||
            state->previous.y_position != points[0].y_position) {
            *event = KCT_TOUCH_CONTROLLERS_EVENT_MOVE;
        }
    }

    state->previously_pressed = pressed;
    if(pressed) {
        state->previous = points[0];
    }

    return ESP_OK;
}

/// @brief Check changes using subtraction without squared-distance overflow.
static bool kct_touch_moved(const kct_touch_controllers_point *previous,
    const kct_touch_controllers_point *current, uint16_t minimum)
{
    uint32_t horizontal = previous->x_position > current->x_position ?
        previous->x_position - current->x_position :
        current->x_position - previous->x_position;
    uint32_t vertical = previous->y_position > current->y_position ?
        previous->y_position - current->y_position :
        current->y_position - previous->y_position;
    return horizontal >= minimum || vertical >= minimum;
}

esp_err_t kct_touch_controllers_get_filtered_event(
    kct_touch_controllers_filter_state *state,
    const kct_touch_controllers_filter_configuration *configuration,
    const kct_touch_controllers_point *points, size_t count,
    kct_touch_controllers_event *event)
{
    if(state == NULL || event == NULL || (count != 0u && points == NULL)) {
        return ESP_ERR_INVALID_ARG;
    }

    const uint8_t stable = configuration != NULL &&
        configuration->stable_sample_count > 1u ?
        configuration->stable_sample_count : 1u;
    const uint16_t minimum = configuration != NULL &&
        configuration->minimum_movement_pixels > 1u ?
        configuration->minimum_movement_pixels : 1u;
    const bool pressed = count != 0u && points[0].is_pressed;
    *event = KCT_TOUCH_CONTROLLERS_EVENT_NONE;

    if(!pressed) {
        state->candidate_sample_count = 0u;
        if(state->events.previously_pressed) {
            if(state->release_sample_count < stable) {
                state->release_sample_count++;
            }
            if(state->release_sample_count >= stable) {
                state->events.previously_pressed = false;
                state->release_sample_count = 0u;
                *event = KCT_TOUCH_CONTROLLERS_EVENT_RELEASE;
            }
        }

        return ESP_OK;
    }
    state->release_sample_count = 0u;

    if(state->events.previously_pressed &&
        state->events.previous.contact_identifier ==
            points[0].contact_identifier) {
        state->candidate_sample_count = 0u;
        if(kct_touch_moved(&state->events.previous, &points[0], minimum)) {
            state->events.previous = points[0];
            *event = KCT_TOUCH_CONTROLLERS_EVENT_MOVE;
        }

        return ESP_OK;
    }

    if(state->candidate_sample_count == 0u ||
        state->candidate.contact_identifier !=
            points[0].contact_identifier) {
        state->candidate = points[0];
        state->candidate_sample_count = 1u;
    } else if(state->candidate_sample_count < stable) {
        state->candidate_sample_count++;
    }

    if(state->candidate_sample_count >= stable) {
        state->events.previously_pressed = true;
        state->events.previous = points[0];
        state->candidate_sample_count = 0u;
        *event = KCT_TOUCH_CONTROLLERS_EVENT_PRESS;
    }

    return ESP_OK;
}

// End of file.
