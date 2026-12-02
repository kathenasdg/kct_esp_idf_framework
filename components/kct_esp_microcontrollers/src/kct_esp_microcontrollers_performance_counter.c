///
/// @file kct_esp_microcontrollers_performance_counter.c
///
/// @brief Execution timing implementation.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include "esp_timer.h"

#include "kct_esp_microcontrollers_performance_counter.h"

int64_t kct_esp_microcontrollers_begin_performance_counter(void)
{
    return esp_timer_get_time();
}

void kct_esp_microcontrollers_end_performance_counter(
    kct_esp_microcontrollers_performance_counter *counter, int64_t start_microseconds)
{
    kct_esp_microcontrollers_record_performance_counter(counter,
        (uint64_t)(esp_timer_get_time() - start_microseconds));
}

// End of file.
