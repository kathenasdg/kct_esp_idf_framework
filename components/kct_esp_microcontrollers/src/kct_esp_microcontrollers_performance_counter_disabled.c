///
/// @file kct_esp_microcontrollers_performance_counter_disabled.c
///
/// @brief Execution timing implementation.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include "kct_esp_microcontrollers_performance_counter.h"

int64_t kct_esp_microcontrollers_begin_performance_counter(void)
{
    return 0;
}

void kct_esp_microcontrollers_end_performance_counter(
    kct_esp_microcontrollers_performance_counter *counter, int64_t start_microseconds)
{
    (void)counter;
    (void)start_microseconds;
}

// End of file.
