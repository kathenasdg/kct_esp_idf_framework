///
/// @file kct_lvgl_system_events.h
///
/// @brief Caller-owned LVGL wake event for timer-driven scheduling.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#include "kct_lvgl_system.h"

/// @brief A caller-owned binary wake event. Zero-initialize before creating.
/// @note Stop all producers and the owner wait before destroying the event.
typedef struct {
    SemaphoreHandle_t semaphore;
} kct_lvgl_system_event;

esp_err_t kct_lvgl_system_event_initialize(kct_lvgl_system_event *event);
void kct_lvgl_system_event_deinitialize(kct_lvgl_system_event *event);

/// @brief Wake the owner from another task; repeated signals coalesce.
/// @note Publish application data using its own synchronized queue or lock.
void kct_lvgl_system_event_signal(kct_lvgl_system_event *event);

/// @brief Wait for a signal or the next LVGL timer deadline, in milliseconds.
/// @details Only the LVGL owner waits. A signal sent before waiting is retained.
/// Use a smaller deadline when application timers need more frequent processing.
esp_err_t kct_lvgl_system_event_wait(kct_lvgl_system_event *event,
    uint32_t delay_milliseconds);

// End of file.
