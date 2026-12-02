///
/// @file overkill_fps.c
///
/// @brief A small redraw counter that does not assume a fixed loop rate.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include "overkill_fps.h"

#include <limits.h>
#include <stddef.h>

void kct_overkill_fps_start(kct_overkill_fps *meter, int64_t now_milliseconds)
{
    if(meter == NULL) {
        return;
    }
    meter->painted_frames = 0u;
    meter->last_frames_per_second = 0u;
    meter->window_started_milliseconds = now_milliseconds;
    meter->rendered_in_cycle = false;
}

void kct_overkill_fps_refresh_started(kct_overkill_fps *meter)
{
    if(meter != NULL) {
        // An empty LVGL refresh cycle is not a displayed frame.
        meter->rendered_in_cycle = false;
    }
}

void kct_overkill_fps_render_started(kct_overkill_fps *meter)
{
    if(meter != NULL) {
        // A single cycle can draw several strips; count them only once.
        meter->rendered_in_cycle = true;
    }
}

void kct_overkill_fps_refresh_finished(kct_overkill_fps *meter)
{
    if(meter != NULL && meter->rendered_in_cycle) {
        if(meter->painted_frames < UINT32_MAX) {
            meter->painted_frames++;
        }
        meter->rendered_in_cycle = false;
    }
}

bool kct_overkill_fps_sample(kct_overkill_fps *meter, int64_t now_milliseconds)
{
    if(meter == NULL || now_milliseconds < meter->window_started_milliseconds) {
        return false;
    }
    int64_t elapsed_milliseconds = now_milliseconds - meter->window_started_milliseconds;
    if(elapsed_milliseconds < 1000) {
        return false;
    }

    // Count actual redraws, not calls to the application or LVGL loop.
    // Divide first to keep a long running count from overflowing.
    uint64_t rate = (uint64_t)meter->painted_frames * 1000u;
    rate /= (uint64_t)elapsed_milliseconds;
    if(rate > UINT32_MAX) {
        rate = UINT32_MAX;
    }
    meter->last_frames_per_second = (uint32_t)rate;
    meter->painted_frames = 0u;
    meter->window_started_milliseconds = now_milliseconds;

    return true;
}

// End of file.
