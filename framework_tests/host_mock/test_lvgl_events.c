///
/// @file test_lvgl_events.c
///
/// @brief Verify coalesced wake events and deadline waits.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <assert.h>

#include "kct_lvgl_system_events.h"

struct kct_mock_semaphore { bool signalled; };
static struct kct_mock_semaphore semaphore;
static uint32_t waited;
static bool woke;

SemaphoreHandle_t xSemaphoreCreateBinary(void)
{
    semaphore.signalled = false;
    return &semaphore;
}

int xSemaphoreGive(SemaphoreHandle_t handle)
{
    bool previous = handle->signalled;
    handle->signalled = true;
    return previous ? pdFALSE : pdTRUE;
}

int xSemaphoreTake(SemaphoreHandle_t handle, uint32_t ticks)
{
    waited = ticks;
    woke = handle->signalled;
    handle->signalled = false;
    return woke ? pdTRUE : pdFALSE;
}

void vSemaphoreDelete(SemaphoreHandle_t handle)
{
    assert(handle == &semaphore);
}

int main(void)
{
    kct_lvgl_system_event event = {0};
    assert(kct_lvgl_system_event_wait(&event, 1u) == ESP_ERR_INVALID_STATE);
    assert(kct_lvgl_system_event_initialize(&event) == ESP_OK);
    assert(kct_lvgl_system_event_initialize(&event) == ESP_ERR_INVALID_STATE);
    kct_lvgl_system_event_signal(&event);
    kct_lvgl_system_event_signal(&event);
    assert(kct_lvgl_system_event_wait(&event, 200u) == ESP_OK);
    assert(woke && waited == 200u);
    assert(kct_lvgl_system_event_wait(&event, UINT32_MAX) == ESP_OK);
    assert(!woke && waited == 1000u);
    kct_lvgl_system_event_deinitialize(&event);
    assert(event.semaphore == NULL);
    return 0;
}

// End of file.
