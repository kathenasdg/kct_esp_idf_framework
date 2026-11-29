///
/// @file test_motion_visual_sample.c
///
/// @brief Check discrete wrist-step display updates and stage transitions.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <assert.h>
#include <stddef.h>
#include <stdint.h>

#include "motion_visual_sample.h"

int main(void)
{
    size_t joint = 99u;
    int32_t steps = 0;

    // The four relative targets represent 30.6 degrees of travel from
    // the neutral position, then a full 61.2 degrees in reverse.
    assert(kct_motion_visual_stage_steps(
        KCT_MOTION_VISUAL_TOP_POSITIVE, &joint, &steps));
    assert(joint == 0u && steps == 17);
    assert(kct_motion_visual_stage_steps(
        KCT_MOTION_VISUAL_TOP_NEGATIVE, &joint, &steps));
    assert(joint == 0u && steps == -34);
    assert(kct_motion_visual_stage_steps(
        KCT_MOTION_VISUAL_SIDE_NEGATIVE, &joint, &steps));
    assert(joint == 1u && steps == -17);
    assert(kct_motion_visual_stage_steps(
        KCT_MOTION_VISUAL_SIDE_POSITIVE, &joint, &steps));
    assert(joint == 1u && steps == 34);
    assert(!kct_motion_visual_stage_steps(
        (kct_motion_visual_phase)-1, &joint, &steps));
    assert(!kct_motion_visual_stage_steps(
        KCT_MOTION_VISUAL_TOP_POSITIVE, NULL, &steps));
    assert(!kct_motion_visual_stage_steps(
        KCT_MOTION_VISUAL_TOP_POSITIVE, &joint, NULL));
    assert(KCT_MOTION_VISUAL_STAGE_COUNT == 4);
    assert(KCT_MOTION_VISUAL_STEPS_TO_END == 17);

    kct_motion_visual_sampler sampler = {0};
    kct_motion_visual_sample sample = {0};
    assert(kct_motion_visual_sample_next(&sampler, 100u,
        0, 0, KCT_MOTION_VISUAL_TOP_POSITIVE,
        false, &sample));
    assert(sample.elapsed_seconds == 0u);
    assert(sample.direction == KCT_MOTION_VISUAL_STILL);
    assert(!kct_motion_visual_sample_next(&sampler, 120u,
        0, 0, KCT_MOTION_VISUAL_TOP_POSITIVE,
        false, &sample));

    // A new full step is reported immediately, even within the same
    // second. This makes the display visibly jump 1.8 degrees per step.
    assert(kct_motion_visual_sample_next(&sampler, 600u,
        1800, 0, KCT_MOTION_VISUAL_TOP_POSITIVE,
        false, &sample));
    assert(sample.elapsed_seconds == 0u);
    assert(sample.direction == KCT_MOTION_VISUAL_INCREASING);
    assert(!kct_motion_visual_sample_next(&sampler, 620u,
        1800, 0, KCT_MOTION_VISUAL_TOP_POSITIVE,
        false, &sample));
    assert(kct_motion_visual_sample_next(&sampler, 900u,
        3600, 0, KCT_MOTION_VISUAL_TOP_POSITIVE,
        false, &sample));
    assert(sample.direction == KCT_MOTION_VISUAL_INCREASING);

    // The elapsed-time label continues advancing during a long pause.
    assert(kct_motion_visual_sample_next(&sampler, 1200u,
        3600, 0, KCT_MOTION_VISUAL_TOP_POSITIVE,
        false, &sample));
    assert(sample.elapsed_seconds == 1u);
    assert(sample.direction == KCT_MOTION_VISUAL_STILL);

    // Phase changes are published immediately. They do not compare an
    // angle against the previous axis or imply a nonexistent step.
    assert(kct_motion_visual_sample_next(&sampler, 1220u,
        30600, 0, KCT_MOTION_VISUAL_TOP_NEGATIVE,
        false, &sample));
    assert(sample.direction == KCT_MOTION_VISUAL_STILL);
    assert(kct_motion_visual_sample_next(&sampler, 1700u,
        28800, 0, KCT_MOTION_VISUAL_TOP_NEGATIVE,
        false, &sample));
    assert(sample.direction == KCT_MOTION_VISUAL_DECREASING);
    assert(kct_motion_visual_sample_next(&sampler, 1720u,
        -30600, 0, KCT_MOTION_VISUAL_SIDE_NEGATIVE,
        false, &sample));
    assert(sample.position_millidegrees == 0);
    assert(sample.direction == KCT_MOTION_VISUAL_STILL);
    assert(kct_motion_visual_sample_next(&sampler, 2120u,
        -30600, -1800, KCT_MOTION_VISUAL_SIDE_NEGATIVE,
        false, &sample));
    assert(sample.direction == KCT_MOTION_VISUAL_DECREASING);
    assert(kct_motion_visual_sample_next(&sampler, 2140u,
        -30600, -30600, KCT_MOTION_VISUAL_SIDE_POSITIVE,
        false, &sample));
    assert(sample.direction == KCT_MOTION_VISUAL_STILL);
    assert(kct_motion_visual_sample_next(&sampler, 2800u,
        -30600, -28800, KCT_MOTION_VISUAL_SIDE_POSITIVE,
        false, &sample));
    assert(sample.direction == KCT_MOTION_VISUAL_INCREASING);
    assert(kct_motion_visual_sample_next(&sampler, 3000u,
        -30600, 30600, KCT_MOTION_VISUAL_SIDE_POSITIVE,
        true, &sample));
    assert(sample.finished);
    assert(!kct_motion_visual_sample_next(&sampler, 4000u,
        -30600, 30600, KCT_MOTION_VISUAL_SIDE_POSITIVE,
        true, &sample));

    // RESTART clears elapsed time and returns both views to zero.
    kct_motion_visual_sampler restarted = {0};
    assert(kct_motion_visual_sample_next(&restarted, 10000u,
        0, 0, KCT_MOTION_VISUAL_TOP_POSITIVE,
        false, &sample));
    assert(sample.elapsed_seconds == 0u);
    assert(sample.top_millidegrees == 0);
    assert(sample.side_millidegrees == 0);

    // An unsigned clock wraps safely while steps continue being published.
    kct_motion_visual_sampler wrapped = {0};
    assert(kct_motion_visual_sample_next(&wrapped, UINT32_MAX - 499u,
        0, 0, KCT_MOTION_VISUAL_TOP_POSITIVE,
        false, &sample));
    assert(kct_motion_visual_sample_next(&wrapped, 500u,
        1800, 0, KCT_MOTION_VISUAL_TOP_POSITIVE,
        false, &sample));
    assert(sample.elapsed_seconds == 1u);
    assert(!kct_motion_visual_sample_next(NULL, 0u, 0, 0,
        KCT_MOTION_VISUAL_TOP_POSITIVE, false, &sample));
    assert(!kct_motion_visual_sample_next(&wrapped, 0u, 0,
        0, (kct_motion_visual_phase)-1, false, &sample));
    return 0;
}

// End of file.
