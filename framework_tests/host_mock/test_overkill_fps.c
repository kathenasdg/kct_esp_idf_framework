///
/// @file test_overkill_fps.c
///
/// @brief Test completed-frame counting independently from LVGL hardware.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

// Check the FPS meter with explicitly supplied timestamps, not wall-clock
// delays. A refresh counts as a frame only when drawing occurred.
// The FPS meter uses supplied clock readings, never real elapsed wall time.
// Checks distinguish completed refreshes from render starts and preserve the
// expected integer-window calculations at the measurement boundary.

#include <assert.h>
#include <stdint.h>

#include "overkill_fps.h"

/// @details Only completed flushes count as rendered frames; elapsed-window
/// boundaries control when the displayed rate updates.
int main(void)
{
    // Use fixed sample windows to distinguish full refreshes
    // from render strips and verify rate rounding.
    kct_overkill_fps meter = {0};
    kct_overkill_fps_start(&meter, 1000);

    // A refresh without any drawing must not be called a frame.
    kct_overkill_fps_refresh_started(&meter);
    kct_overkill_fps_refresh_finished(&meter);
    assert(!kct_overkill_fps_sample(&meter, 1999));

    // Many render strips within one refresh count as just one frame.
    // A refresh can have several strips but should contribute one frame.
    for(unsigned int frame = 0u; frame < 30u; frame++) {
        kct_overkill_fps_refresh_started(&meter);
        kct_overkill_fps_render_started(&meter);
        kct_overkill_fps_render_started(&meter);
        kct_overkill_fps_refresh_finished(&meter);
    }
    assert(kct_overkill_fps_sample(&meter, 2000));
    assert(meter.last_frames_per_second == 30u);

    // A later measurement correctly rounds down for an uneven interval.
    for(unsigned int frame = 0u; frame < 50u; frame++) {
        kct_overkill_fps_refresh_started(&meter);
        kct_overkill_fps_render_started(&meter);
        kct_overkill_fps_refresh_finished(&meter);
    }
    assert(kct_overkill_fps_sample(&meter, 3250));
    assert(meter.last_frames_per_second == 40u);

    // Clock rollbacks do not create an invalid or negative reading.
    assert(!kct_overkill_fps_sample(&meter, 3000));
    assert(meter.last_frames_per_second == 40u);

    // The reported rate is not the number of main-loop iterations.
    assert(kct_overkill_fps_sample(&meter, 4250));
    assert(meter.last_frames_per_second == 0u);
    return 0;
}

// End of file.
