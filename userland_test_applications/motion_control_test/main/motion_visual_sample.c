///
/// @file motion_visual_sample.c
///
/// @brief Sample two simulated wrist positions without delaying motion.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <stddef.h>

#include "motion_visual_sample.h"

/// @brief Return true for either of the two top-view stages.
static bool is_top_phase(kct_motion_visual_phase phase)
{
    return phase == KCT_MOTION_VISUAL_TOP_POSITIVE ||
        phase == KCT_MOTION_VISUAL_TOP_NEGATIVE;
}

bool kct_motion_visual_stage_steps(kct_motion_visual_phase phase,
    size_t *joint_index, int32_t *signed_steps)
{
    if(joint_index == NULL || signed_steps == NULL ||
        phase < KCT_MOTION_VISUAL_TOP_POSITIVE ||
        phase > KCT_MOTION_VISUAL_SIDE_POSITIVE) {
        return false;
    }
    *joint_index = is_top_phase(phase) ? 0u : 1u;
    switch(phase) {
        case KCT_MOTION_VISUAL_TOP_POSITIVE:
            *signed_steps = 17;
            break;
        case KCT_MOTION_VISUAL_TOP_NEGATIVE:
            *signed_steps = -34;
            break;
        case KCT_MOTION_VISUAL_SIDE_NEGATIVE:
            *signed_steps = -17;
            break;
        case KCT_MOTION_VISUAL_SIDE_POSITIVE:
            *signed_steps = 34;
            break;
        default:
            return false;
    }
    return true;
}

bool kct_motion_visual_sample_next(kct_motion_visual_sampler *sampler,
    uint32_t now_milliseconds, int32_t top_millidegrees, int32_t side_millidegrees,
    kct_motion_visual_phase phase, bool finished,
    kct_motion_visual_sample *sample)
{
    if(sampler == NULL || sample == NULL || sampler->finished_reported ||
        phase < KCT_MOTION_VISUAL_TOP_POSITIVE ||
        phase > KCT_MOTION_VISUAL_SIDE_POSITIVE) {
        return false;
    }

    int32_t active_millidegrees = is_top_phase(phase) ?
        top_millidegrees : side_millidegrees;
    if(!sampler->started) {
        sampler->started = true;
        sampler->started_milliseconds = now_milliseconds;
        sampler->last_second = 0u;
        sampler->previous_millidegrees = active_millidegrees;
        sampler->previous_phase = phase;
        sample->elapsed_seconds = 0u;
        sample->direction = KCT_MOTION_VISUAL_STILL;
    } else {
        uint32_t elapsed_seconds =
            (uint32_t)(now_milliseconds - sampler->started_milliseconds) / 1000u;
        // A new phase must be shown immediately even if the last sample
        // was less than a second ago. Otherwise sample every second.
        bool new_phase = phase != sampler->previous_phase;
        // Publish actual discrete step changes without waiting for the
        // next full second. Also refresh the elapsed clock once a second.
        int64_t delta = active_millidegrees - sampler->previous_millidegrees;
        if(elapsed_seconds <= sampler->last_second && !new_phase &&
            !finished && delta == 0) {
            return false;
        }

        sample->elapsed_seconds = elapsed_seconds;
        sample->direction = KCT_MOTION_VISUAL_STILL;
        if(!new_phase) {
            int64_t difference = active_millidegrees -
                sampler->previous_millidegrees;
            if(difference > 0) {
                sample->direction = KCT_MOTION_VISUAL_INCREASING;
            } else if(difference < 0) {
                sample->direction = KCT_MOTION_VISUAL_DECREASING;
            }
        }
        sampler->last_second = elapsed_seconds;
        sampler->previous_millidegrees = active_millidegrees;
        sampler->previous_phase = phase;
    }

    sample->position_millidegrees = active_millidegrees;
    sample->top_millidegrees = top_millidegrees;
    sample->side_millidegrees = side_millidegrees;
    sample->phase = phase;
    sample->finished = finished;
    sample->failed = false;
    sampler->finished_reported = finished;
    return true;
}

// End of file.
