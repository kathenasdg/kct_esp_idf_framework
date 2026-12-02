///
/// @file motion_visual_sample.h
///
/// @brief Sample two simulated wrist axes for the LVGL test display.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/// @brief Four step-based movements, with speed selected by the user.
/// @details Seventeen 1.8-degree steps give a 30.6-degree endpoint.
/// Unlike the old timed demonstration, elapsed time varies with speed.
enum {
    KCT_MOTION_VISUAL_STAGE_COUNT = 4,
    KCT_MOTION_VISUAL_STEPS_TO_END = 17
};

/// @brief Direction is based on consecutive samples of the active axis.
typedef enum {
    KCT_MOTION_VISUAL_STILL,
    KCT_MOTION_VISUAL_INCREASING,
    KCT_MOTION_VISUAL_DECREASING
} kct_motion_visual_direction;

/// @brief The order of the four distinct movements.
/// @details The top view shows sideways bending first, then the side
/// view shows upward/downward bending. A second simulated joint means
/// the completed top movement does not move the side-view box.
typedef enum {
    KCT_MOTION_VISUAL_TOP_POSITIVE,
    KCT_MOTION_VISUAL_TOP_NEGATIVE,
    KCT_MOTION_VISUAL_SIDE_NEGATIVE,
    KCT_MOTION_VISUAL_SIDE_POSITIVE
} kct_motion_visual_phase;

/// @brief One complete reading passed from the worker to the LVGL task.
typedef struct {
    uint32_t elapsed_seconds;
    int32_t top_millidegrees;
    int32_t side_millidegrees;
    int32_t position_millidegrees;
    kct_motion_visual_phase phase;
    kct_motion_visual_direction direction;
    bool finished;
    bool failed;
} kct_motion_visual_sample;

/// @brief Sampling history stays private to the motion worker.
typedef struct {
    uint32_t started_milliseconds;
    uint32_t last_second;
    int32_t previous_millidegrees;
    kct_motion_visual_phase previous_phase;
    bool started;
    bool finished_reported;
} kct_motion_visual_sampler;

/// @brief Look up a signed count of 1.8-degree steps for each phase.
/// @details The counts are relative to the preceding target: +17 then
/// -34 steps on top, -17 then +34 on the independent side joint.
bool kct_motion_visual_stage_steps(kct_motion_visual_phase phase,
    size_t *joint_index, int32_t *signed_steps);

/// @brief Publish each completed step and each elapsed second.
/// @details Only changes to the active joint affect DIRECTION. At a
/// phase transition its direction is reset to STILL, rather than being
/// computed against the other joint's preceding position. Clock wrap
/// and skipped display seconds never interrupt the motion controller.
bool kct_motion_visual_sample_next(kct_motion_visual_sampler *sampler,
    uint32_t now_milliseconds, int32_t top_millidegrees,
    int32_t side_millidegrees,
    kct_motion_visual_phase phase, bool finished,
    kct_motion_visual_sample *sample);

// End of file.
