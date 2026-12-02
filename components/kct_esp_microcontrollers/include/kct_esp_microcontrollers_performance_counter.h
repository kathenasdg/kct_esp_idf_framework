///
/// @file kct_esp_microcontrollers_performance_counter.h
///
/// @brief Optional allocation-free execution timing counters.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once

#include <stdint.h>

typedef struct {
    uint64_t total_time_microseconds;
    uint32_t minimum_time_microseconds;
    uint32_t maximum_time_microseconds;
    uint32_t invocation_count;
} kct_esp_microcontrollers_performance_counter;

/// @brief Record one duration. Single task owns the counter; no logging.
/// @note Reset before the count or total reaches its saturation limit.
static inline void kct_esp_microcontrollers_record_performance_counter(
    kct_esp_microcontrollers_performance_counter *counter,
    uint64_t duration_microseconds)
{
    if(counter->invocation_count == UINT32_MAX) {
        return;
    }

    const uint32_t duration = duration_microseconds > UINT32_MAX ? UINT32_MAX :
        (uint32_t)duration_microseconds;
    if(counter->invocation_count == 0u ||
        duration < counter->minimum_time_microseconds) {
            counter->minimum_time_microseconds = duration;
    }

    if(duration > counter->maximum_time_microseconds) {
        counter->maximum_time_microseconds = duration;
    }

    counter->total_time_microseconds += duration;
    counter->invocation_count++;
}

/// @brief Begin a timing sample; returns zero when profiling is disabled.
int64_t kct_esp_microcontrollers_begin_performance_counter(void);

/// @brief End a timing sample; does nothing when profiling is disabled.
void kct_esp_microcontrollers_end_performance_counter(
    kct_esp_microcontrollers_performance_counter *counter, int64_t start_microseconds);

// End of file.
