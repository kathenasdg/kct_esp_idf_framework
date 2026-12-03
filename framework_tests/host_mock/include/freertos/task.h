///
/// @file task.h
///
/// @brief Host task delay declaration for deterministic timing mocks.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once
// Task creation and delay calls are handled by host tests, not by FreeRTOS on
// the compiling machine.

#include <stddef.h>
#include <stdint.h>

/// @brief Test replacement for a FreeRTOS scheduler delay.
/// @details The SPI test yields the host thread; reset tests record ticks.
void vTaskDelay(uint32_t ticks);

/// @brief Millisecond task count, simplified for host compilation.
typedef uint32_t TickType_t;

TickType_t xTaskGetTickCount(void);

/// @brief Match ESP-IDF's main-task stack watermark call for syntax checks.
/// @details No task is created by this mock. A null handle means this task.
typedef struct kct_mock_task_handle *TaskHandle_t;
uint32_t uxTaskGetStackHighWaterMark(TaskHandle_t task);

void vTaskDelayUntil(TickType_t *last_wake, TickType_t ticks);

/// @brief Run the PCM writer on a native host thread in its own test.
int xTaskCreate(void (*function)(void *), const char *name,
    uint32_t stack_depth, void *parameter, unsigned int priority,
    TaskHandle_t *handle);
int xTaskCreatePinnedToCore(void (*function)(void *), const char *name,
    uint32_t stack_depth, void *parameter, unsigned int priority,
    TaskHandle_t *handle, int core);
void vTaskDelete(TaskHandle_t handle);

typedef unsigned int UBaseType_t;
typedef uint32_t configRUN_TIME_COUNTER_TYPE;
typedef struct {
    TaskHandle_t xHandle;
    configRUN_TIME_COUNTER_TYPE ulRunTimeCounter;
} TaskStatus_t;
UBaseType_t uxTaskGetNumberOfTasks(void);
UBaseType_t uxTaskGetSystemState(TaskStatus_t *tasks, UBaseType_t capacity,
    configRUN_TIME_COUNTER_TYPE *total);
TaskHandle_t xTaskGetIdleTaskHandleForCore(int core);

// End of file.
