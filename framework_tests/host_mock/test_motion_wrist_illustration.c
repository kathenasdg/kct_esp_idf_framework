///
/// @file test_motion_wrist_illustration.c
///
/// @brief Verify side and top mechanical box sections and position bar.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <assert.h>
#include <stddef.h>
#include <stdint.h>

#include "motion_wrist_illustration.h"

/// @brief All four outside edges must form a closed rectangular outline.
/// @details Rotation must preserve shared corners, not leave visual gaps.
static void check_closed_box(
    const kct_motion_wrist_stroke box[KCT_MOTION_BOX_SEGMENT_COUNT])
{
    for(size_t index = 0u; index < KCT_MOTION_BOX_CENTRE_LINE;
        index++) {
        size_t next = (index + 1u) % KCT_MOTION_BOX_CENTRE_LINE;
        assert(box[index].end.x == box[next].start.x);
        assert(box[index].end.y == box[next].start.y);
    }
}

int main(void)
{
    kct_motion_wrist_stroke side[KCT_MOTION_BOX_SEGMENT_COUNT];
    kct_motion_wrist_stroke top[KCT_MOTION_BOX_SEGMENT_COUNT];
    kct_motion_wrist_stroke fixed[KCT_MOTION_BOX_SEGMENT_COUNT];

    // At zero degrees the side member extends right as a rectangle.
    assert(kct_motion_wrist_project_box(false, 0,
        120, 70, 100, side));
    check_closed_box(side);
    assert(side[KCT_MOTION_BOX_EDGE_ONE].start.x == 120);
    assert(side[KCT_MOTION_BOX_EDGE_ONE].start.y == 61);
    assert(side[KCT_MOTION_BOX_EDGE_ONE].end.x == 168);
    assert(side[KCT_MOTION_BOX_EDGE_ONE].end.y == 61);
    assert(side[KCT_MOTION_BOX_EDGE_TWO].end.y == 79);
    assert(side[KCT_MOTION_BOX_CENTRE_LINE].start.y == 70);

    // Positive rotation raises the right-hand end; negative lowers it.
    assert(kct_motion_wrist_project_box(false, 30000,
        120, 70, 100, side));
    check_closed_box(side);
    assert(side[KCT_MOTION_BOX_CENTRE_LINE].end.y < 70);
    assert(kct_motion_wrist_project_box(false, -15000,
        120, 70, 100, side));
    check_closed_box(side);
    assert(side[KCT_MOTION_BOX_CENTRE_LINE].end.y > 70);

    // The top-view member points upwards when neutral.
    assert(kct_motion_wrist_project_box(true, 0,
        200, 90, 100, top));
    check_closed_box(top);
    assert(top[KCT_MOTION_BOX_EDGE_ONE].start.x == 189);
    assert(top[KCT_MOTION_BOX_EDGE_ONE].start.y == 90);
    assert(top[KCT_MOTION_BOX_EDGE_ONE].end.y == 40);
    assert(top[KCT_MOTION_BOX_CENTRE_LINE].end.x == 200);
    assert(top[KCT_MOTION_BOX_CENTRE_LINE].end.y == 46);

    // A positive command tilts the top end right; a negative one left.
    assert(kct_motion_wrist_project_box(true, 30000,
        200, 90, 100, top));
    check_closed_box(top);
    assert(top[KCT_MOTION_BOX_CENTRE_LINE].end.x > 200);
    assert(kct_motion_wrist_project_box(true, -15000,
        200, 90, 100, top));
    check_closed_box(top);
    assert(top[KCT_MOTION_BOX_CENTRE_LINE].end.x < 200);

    // Both supports point away from their respective moving members.
    // Their position does not depend on a simulated joint angle.
    assert(kct_motion_wrist_project_support(false,
        120, 70, 100, fixed));
    check_closed_box(fixed);
    assert(fixed[KCT_MOTION_BOX_EDGE_ONE].start.x == 58);
    assert(fixed[KCT_MOTION_BOX_EDGE_TWO].end.y == 81);
    assert(kct_motion_wrist_project_support(true,
        200, 90, 100, fixed));
    check_closed_box(fixed);
    assert(fixed[KCT_MOTION_BOX_EDGE_TWO].end.y == 152);

    // A different scale preserves the shape and changes its size.
    assert(kct_motion_wrist_project_box(false, 0,
        120, 70, 50, side));
    check_closed_box(side);
    assert(side[KCT_MOTION_BOX_EDGE_ONE].end.x == 144);

    // Out-of-range positions are clamped before calculating corners.
    assert(kct_motion_wrist_project_box(false, 90000,
        120, 70, 100, side));
    assert(kct_motion_wrist_project_box(false, 45000,
        120, 70, 100, fixed));
    for(size_t index = 0u; index < KCT_MOTION_BOX_SEGMENT_COUNT;
        index++) {
        assert(side[index].start.x == fixed[index].start.x);
        assert(side[index].start.y == fixed[index].start.y);
        assert(side[index].end.x == fixed[index].end.x);
        assert(side[index].end.y == fixed[index].end.y);
    }

    // The blue position bar remains linear and signed.
    assert(kct_motion_wrist_bar_offset(0, 90) == 0);
    assert(kct_motion_wrist_bar_offset(30000, 90) == 60);
    assert(kct_motion_wrist_bar_offset(-15000, 90) == -30);
    assert(kct_motion_wrist_bar_offset(45000, 90) == 90);
    assert(kct_motion_wrist_bar_offset(-45000, 90) == -90);
    assert(kct_motion_wrist_bar_offset(80000, 90) == 90);

    // Integer positions are clamped. Invalid sizes and pointers still fail.
    assert(kct_motion_wrist_project_box(false, INT32_MIN,
        0, 0, 100, side));
    assert(kct_motion_wrist_project_box(true, INT32_MAX,
        0, 0, 100, top));
    assert(!kct_motion_wrist_project_box(false, 0,
        0, 0, 0, side));
    assert(!kct_motion_wrist_project_box(true, 0,
        0, 0, 201, top));
    assert(!kct_motion_wrist_project_box(true, 0,
        0, 0, 100, NULL));
    assert(!kct_motion_wrist_project_support(false,
        0, 0, 0, fixed));
    assert(!kct_motion_wrist_project_support(true,
        0, 0, 100, NULL));
    assert(kct_motion_wrist_bar_offset(INT32_MIN, 90) == -90);
    assert(kct_motion_wrist_bar_offset(10000, 0) == 0);
    return 0;
}

// End of file.
