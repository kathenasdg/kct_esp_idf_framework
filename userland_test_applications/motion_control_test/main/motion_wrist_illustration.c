///
/// @file motion_wrist_illustration.c
///
/// @brief Calculate mechanical box-section outlines for the LVGL display.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include "motion_wrist_illustration.h"

#include <stddef.h>

/// @brief One line in coordinates relative to the fixed joint pivot.
typedef struct {
    int16_t start_x;
    int16_t start_y;
    int16_t end_x;
    int16_t end_y;
} kct_motion_box_local_line;

// The first four strokes form a closed rectangle. The fifth is a centre
// reference line, making each member read as a rigid, hollow box section.
// These drawings deliberately contain no palm, finger or forearm geometry.
static const kct_motion_box_local_line moving_side[] = {
    {0, -9, 48, -9},
    {48, -9, 48, 9},
    {48, 9, 0, 9},
    {0, 9, 0, -9},
    {6, 0, 42, 0}
};

static const kct_motion_box_local_line moving_top[] = {
    {-11, 0, -11, -50},
    {-11, -50, 11, -50},
    {11, -50, 11, 0},
    {11, 0, -11, 0},
    {0, -5, 0, -44}
};

static const kct_motion_box_local_line support_side[] = {
    {-62, -11, 0, -11},
    {0, -11, 0, 11},
    {0, 11, -62, 11},
    {-62, 11, -62, -11},
    {-56, 0, -6, 0}
};

static const kct_motion_box_local_line support_top[] = {
    {-13, 0, 13, 0},
    {13, 0, 13, 62},
    {13, 62, -13, 62},
    {-13, 62, -13, 0},
    {0, 6, 0, 56}
};

/// @brief Restrict the displayed position to the configured joint range.
static int32_t constrain_angle(int32_t millidegrees)
{
    if(millidegrees < -45000) return -45000;
    if(millidegrees > 45000) return 45000;
    return millidegrees;
}

/// @brief Approximate sine and cosine using integer Q15 table segments.
/// @details Values are every 1.8 degrees, matching the motor's full step.
/// Linear interpolation also handles arbitrary integer millidegree angles.
/// A joint at rest uses an exact integer identity transform.
static void wrist_rotation(int32_t millidegrees,
    int32_t *cosine, int32_t *sine)
{
    static const int32_t sine_table[26] = {
        0, 1029, 2058, 3084, 4107, 5126, 6140,
        7148, 8149, 9142, 10126, 11100, 12063, 13014,
        13952, 14876, 15786, 16680, 17558, 18418, 19261,
        20084, 20887, 21670, 22431, 23170
    };
    static const int32_t cosine_table[26] = {
        32768, 32752, 32703, 32623, 32510, 32365, 32188,
        31979, 31739, 31467, 31164, 30831, 30467, 30073,
        29649, 29197, 28715, 28205, 27667, 27102, 26510,
        25892, 25248, 24580, 23887, 23170
    };
    int32_t angle = constrain_angle(millidegrees);
    bool negative = angle < 0;
    if(negative) angle = -angle;
    size_t index = (size_t)(angle / 1800);
    int32_t remainder = angle % 1800;
    int32_t sin_value = sine_table[index];
    int32_t cos_value = cosine_table[index];
    if(remainder != 0 && index < 25u) {
        sin_value += (sine_table[index + 1u] - sin_value) *
            remainder / 1800;
        cos_value += (cosine_table[index + 1u] - cos_value) *
            remainder / 1800;
    }
    *cosine = cos_value;
    *sine = negative ? -sin_value : sin_value;
}

/// @brief Round a signed ratio symmetrically, including negative values.
static int32_t round_ratio(int64_t numerator, int64_t denominator)
{
    return (int32_t)(numerator >= 0 ?
        (numerator + denominator / 2) / denominator :
        -((-numerator + denominator / 2) / denominator));
}

/// @brief Rotate and scale a coordinate in Q15 without libm.
static kct_motion_wrist_point project_point(int32_t x, int32_t y,
    int32_t cosine, int32_t sine, int32_t pivot_x, int32_t pivot_y,
    int32_t scale_percent)
{
    const int64_t denominator = INT64_C(32768) * 100;
    kct_motion_wrist_point point = {
        .x = pivot_x + round_ratio((int64_t)scale_percent *
            (x * (int64_t)cosine + y * (int64_t)sine), denominator),
        .y = pivot_y + round_ratio((int64_t)scale_percent *
            (y * (int64_t)cosine - x * (int64_t)sine), denominator)
    };
    return point;
}

/// @brief Convert the box outline to display coordinates once per frame.
static bool project_box(const kct_motion_box_local_line *outline,
    int32_t millidegrees, int32_t pivot_x, int32_t pivot_y,
    int32_t scale_percent,
    kct_motion_wrist_stroke strokes[KCT_MOTION_BOX_SEGMENT_COUNT])
{
    if(outline == NULL || strokes == NULL ||
        scale_percent < 25 || scale_percent > 200) {
        return false;
    }
    int32_t cosine = 0;
    int32_t sine = 0;
    wrist_rotation(millidegrees, &cosine, &sine);
    for(size_t index = 0u; index < KCT_MOTION_BOX_SEGMENT_COUNT;
        index++) {
        const kct_motion_box_local_line *local = &outline[index];
        strokes[index].start = project_point(local->start_x,
            local->start_y, cosine, sine, pivot_x, pivot_y, scale_percent);
        strokes[index].end = project_point(local->end_x,
            local->end_y, cosine, sine, pivot_x, pivot_y, scale_percent);
    }
    return true;
}

bool kct_motion_wrist_project_box(bool top_view, int32_t millidegrees,
    int32_t pivot_x, int32_t pivot_y, int32_t scale_percent,
    kct_motion_wrist_stroke strokes[KCT_MOTION_BOX_SEGMENT_COUNT])
{
    // The top view is observed from above; reverse the angle sign so
    // a positive command moves the far end to the right of the screen.
    return project_box(top_view ? moving_top : moving_side,
        top_view ? -millidegrees : millidegrees, pivot_x, pivot_y,
        scale_percent, strokes);
}

bool kct_motion_wrist_project_support(bool top_view,
    int32_t pivot_x, int32_t pivot_y, int32_t scale_percent,
    kct_motion_wrist_stroke strokes[KCT_MOTION_BOX_SEGMENT_COUNT])
{
    // The supporting member stays fixed while the moving member rotates.
    return project_box(top_view ? support_top : support_side,
        0, pivot_x, pivot_y, scale_percent, strokes);
}

int32_t kct_motion_wrist_bar_offset(int32_t millidegrees,
    int32_t half_width)
{
    if(half_width <= 0) return 0;
    return round_ratio((int64_t)constrain_angle(millidegrees) *
        half_width, 45000);
}

// End of file.
