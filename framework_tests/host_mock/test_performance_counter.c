///
/// @file test_performance_counter.c
///
/// @brief Verify enabled and disabled execution timing functions.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <assert.h>
#include <stdint.h>
#include <stdlib.h>

#include "kct_esp_microcontrollers_performance_counter.h"

static uint32_t clock_reads;

int64_t esp_timer_get_time(void)
{
    return (int64_t)(++clock_reads) * 15;
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    const int enabled = atoi(argv[1]);

    kct_esp_microcontrollers_performance_counter counter = {0};

    const int64_t start =
        kct_esp_microcontrollers_begin_performance_counter();
    kct_esp_microcontrollers_end_performance_counter(&counter, start);
    if(enabled) {
        assert(start == 15 && clock_reads == 2u);
        assert(counter.invocation_count == 1u);
        assert(counter.total_time_microseconds == 15u);
    } else {
        assert(start == 0 && clock_reads == 0u);
        assert(counter.invocation_count == 0u);
    }
    return 0;
}

// End of file.
