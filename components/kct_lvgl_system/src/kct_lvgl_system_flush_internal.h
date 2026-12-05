///
/// @file kct_lvgl_system_flush_internal.h
///
/// @brief Private serial flush implementation contract.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once

#include "kct_lvgl_system.h"

void kct_lvgl_system_wait_for_flush(lv_display_t *display);

void kct_lvgl_system_start_flush_worker(kct_lvgl_system *ui);

void kct_lvgl_system_stop_flush_worker(kct_lvgl_system *ui);

void kct_lvgl_system_release_flush_buffer(void);

bool kct_lvgl_system_submit_flush(kct_lvgl_system *ui,
    const lv_area_t *area, const uint16_t *pixels, size_t width, size_t height);

// End of file.
