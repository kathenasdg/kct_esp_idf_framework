///
/// @file motion_wrist_illustration.h
///
/// @brief Project rigid box sections for the top and side wrist views.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once

#include <stdbool.h>
#include <stdint.h>

/// @brief Screen point, with X increasing right and Y increasing down.
typedef struct {
    int32_t x;
    int32_t y;
} kct_motion_wrist_point;

/// @brief One edge or centre line of a rectangular mechanical section.
typedef struct {
    kct_motion_wrist_point start;
    kct_motion_wrist_point end;
} kct_motion_wrist_stroke;

/// @brief Four box-section edges and a central reference line.
/// @details Keeping a fixed segment count permits both views to reuse
/// persistent LVGL line objects throughout the simulation and restarts.
typedef enum {
    KCT_MOTION_BOX_EDGE_ONE,
    KCT_MOTION_BOX_EDGE_TWO,
    KCT_MOTION_BOX_EDGE_THREE,
    KCT_MOTION_BOX_EDGE_FOUR,
    KCT_MOTION_BOX_CENTRE_LINE,
    KCT_MOTION_BOX_SEGMENT_COUNT
} kct_motion_box_segment;

/// @brief Project the moving box section in either view.
/// @details The side view points right at zero degrees; the top view
/// points upwards. Positive movement raises the side section and tilts
/// the top section right. Each view has its own joint angle.
/// @param top_view True for a top view, false for a side view.
/// @param millidegrees Position, clamped to -45000 through +45000.
/// @param pivot_x Joint centre on the display's horizontal axis.
/// @param pivot_y Joint centre on the display's vertical axis.
/// @param scale_percent Drawing size, from 25 to 200 percent.
/// @param strokes Five caller-owned output segments.
/// @return False if the scale or output pointer is invalid.
bool kct_motion_wrist_project_box(bool top_view, int32_t millidegrees,
    int32_t pivot_x, int32_t pivot_y, int32_t scale_percent,
    kct_motion_wrist_stroke strokes[KCT_MOTION_BOX_SEGMENT_COUNT]);

/// @brief Project the stationary box section attached to the pivot.
/// @details The side support points left; the top support points down.
/// Unlike the moving section, it is unaffected by the joint angle.
/// @return False for an invalid scale or output pointer.
bool kct_motion_wrist_project_support(bool top_view,
    int32_t pivot_x, int32_t pivot_y, int32_t scale_percent,
    kct_motion_wrist_stroke strokes[KCT_MOTION_BOX_SEGMENT_COUNT]);

/// @brief Map an angle onto a straight signed position bar.
/// @return Negative pixels to the left of zero, positive pixels to the
/// right, limited to the provided half-width.
int32_t kct_motion_wrist_bar_offset(int32_t millidegrees,
    int32_t half_width);

// End of file.
