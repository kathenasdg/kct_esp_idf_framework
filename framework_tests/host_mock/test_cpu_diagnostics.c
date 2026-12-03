///
/// @file test_cpu_diagnostics.c
///
/// @brief Per-core idle statistics interval regression.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <assert.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "kct_esp_microcontrollers_cpu_diagnostics.h"

struct kct_mock_task_handle { int core; };
static struct kct_mock_task_handle handles[2];
static uint32_t total = 1000u;
static uint32_t idle[2] = {500u, 400u};
static bool omit;

UBaseType_t uxTaskGetNumberOfTasks(void) { return configNUMBER_OF_CORES; }
TaskHandle_t xTaskGetIdleTaskHandleForCore(int core) { return &handles[core]; }
UBaseType_t uxTaskGetSystemState(TaskStatus_t *tasks, UBaseType_t capacity,
    configRUN_TIME_COUNTER_TYPE *runtime)
{
    *runtime = total;
    if(omit) return 0u;
    for(UBaseType_t index = 0u; index < capacity; index++) {
        tasks[index] = (TaskStatus_t){&handles[index], idle[index]};
    }
    return capacity;
}

int main(void)
{
    kct_esp_microcontrollers_cpu_diagnostics diagnostics = {0};
    assert(kct_esp_microcontrollers_sample_cpu_diagnostics(&diagnostics) == ESP_OK);
    assert(!diagnostics.interval_valid);
    total += 1000u;
    idle[0] += 750u;
    idle[1] += 250u;
    assert(kct_esp_microcontrollers_sample_cpu_diagnostics(&diagnostics) == ESP_OK);
    assert(diagnostics.interval_valid && diagnostics.core_count == configNUMBER_OF_CORES);
    assert(diagnostics.busy_permille[0] == 250u);
    assert(diagnostics.busy_permille[1] == (configNUMBER_OF_CORES == 2 ? 750u : 0u));
    total = 10u;
    idle[0] = idle[1] = 0u;
    assert(kct_esp_microcontrollers_sample_cpu_diagnostics(&diagnostics) == ESP_OK);
    assert(!diagnostics.interval_valid);
    omit = true;
    assert(kct_esp_microcontrollers_sample_cpu_diagnostics(&diagnostics) == ESP_ERR_INVALID_STATE);
    assert(!diagnostics.interval_valid);
    return 0;
}

// End of file.
