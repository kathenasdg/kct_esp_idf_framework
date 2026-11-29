///
/// @file task.h
///
/// @brief Mock worker-task declarations for the USB driver tests.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once
// USB task functions are backed by pthreads and deliberately bounded fixture
// behaviour.

#include <stdint.h>
#include "freertos/FreeRTOS.h"

typedef struct mock_task *TaskHandle_t;

BaseType_t xTaskCreate(void (*task)(void *), const char *name,
    uint32_t stack_size, void *argument, BaseType_t priority,
    TaskHandle_t *handle);
void vTaskDelete(TaskHandle_t handle);
void vTaskDelay(TickType_t ticks);

// End of file.
