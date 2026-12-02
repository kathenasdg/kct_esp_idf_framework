///
/// @file overkill_fps.h
///
/// @brief Count completed redraws for the LVGL showcase.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once

#include <stdbool.h>
#include <stdint.h>

/// @brief A small, caller-owned counter; it needs no heap memory.
typedef struct {
    uint32_t painted_frames;
    uint32_t last_frames_per_second;
    int64_t window_started_milliseconds;
    bool rendered_in_cycle;
} kct_overkill_fps;

/// @brief Start a one-second measurement window.
void kct_overkill_fps_start(kct_overkill_fps *meter, int64_t now_milliseconds);

/// @brief LVGL has started a new refresh cycle.
/// @note Some cycles do not render anything and must not count as frames.
void kct_overkill_fps_refresh_started(kct_overkill_fps *meter);

/// @brief LVGL began drawing at least one invalidated area.
void kct_overkill_fps_render_started(kct_overkill_fps *meter);

/// @brief Record one completed refresh, but only if it drew pixels.
void kct_overkill_fps_refresh_finished(kct_overkill_fps *meter);

/// @brief Update the displayed rate after a complete sampling window.
/// @return True once a new reading is ready for display.
bool kct_overkill_fps_sample(kct_overkill_fps *meter, int64_t now_milliseconds);

// End of file.
