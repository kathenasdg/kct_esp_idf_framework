///
/// @file test_version.c
///
/// @brief Verify the four-element framework version declaration matches the
/// release.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <assert.h>
#include <stdint.h>

#include "version.h"

#include "kct_esp_microcontrollers_performance_counter.h"

/// @brief Compare compile-time version with release 2026.12.3.0.
/// @details Also verifies that version[4] contains exactly four entries and
/// preserves the public major/minor/bugfix/quirking order.
/// @return Zero if the version metadata matches the requested release.
/// @details Release metadata now tracks feature and integration changes.
int main(void)
{
    // This assertion is intentionally tied to embedded metadata; comments-only
    // releases must update it. Validate each independently named component
    // before checking the array.
    assert(version_major == 2026u);
    assert(version_minor == 12u);
    assert(version_bugfix == 3u);
    assert(version_development_team_quirking == 0u);
    // Detect accidental resizing or reordering of the four-part version array.
    assert(sizeof version / sizeof version[0] == 4u);
    assert(version[0] == version_major);
    assert(version[1] == version_minor);
    assert(version[2] == version_bugfix);
    assert(version[3] == version_development_team_quirking);

    kct_esp_microcontrollers_performance_counter counter = {0};
    kct_esp_microcontrollers_record_performance_counter(&counter, 15u);
    kct_esp_microcontrollers_record_performance_counter(&counter, 3u);
    kct_esp_microcontrollers_record_performance_counter(&counter, 25u);
    assert(counter.total_time_microseconds == 43u &&
        counter.invocation_count == 3u);
    assert(counter.minimum_time_microseconds == 3u &&
        counter.maximum_time_microseconds == 25u);

    return 0;
}

// End of file.
