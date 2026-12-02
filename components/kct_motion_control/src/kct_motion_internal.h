///
/// @file kct_motion_internal.h
///
/// @brief Shared checks used by both motion planner sources.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once

#include "kct_motion_control.h"

/// @brief Verify a complete trajectory using conservative integer limits.
/// @note This is internal and does not add a public application API.
esp_err_t kct_motion_validate_segment(const kct_motion_control *control,
    const int32_t *start, const int32_t *destination,
    uint32_t duration_milliseconds);

// End of file.
