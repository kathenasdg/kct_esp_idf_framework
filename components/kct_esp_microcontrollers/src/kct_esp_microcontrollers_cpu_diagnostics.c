///
/// @file kct_esp_microcontrollers_cpu_diagnostics.c
///
/// @brief FreeRTOS per-core idle runtime sampling.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <stdlib.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "kct_esp_microcontrollers_cpu_diagnostics.h"

esp_err_t kct_esp_microcontrollers_sample_cpu_diagnostics(
    kct_esp_microcontrollers_cpu_diagnostics *diagnostics)
{
    if(diagnostics == NULL) return ESP_ERR_INVALID_ARG;
    diagnostics->interval_valid = false;
    const UBaseType_t capacity = uxTaskGetNumberOfTasks();
    if(capacity == 0u) {
        return ESP_ERR_INVALID_SIZE;
    }
    TaskStatus_t *tasks = calloc(capacity, sizeof(*tasks));
    if(tasks == NULL) return ESP_ERR_NO_MEM;
    configRUN_TIME_COUNTER_TYPE total = 0u;
    const UBaseType_t count = uxTaskGetSystemState(tasks, capacity, &total);
    uint64_t idle[2] = {0};
    bool found[2] = {false};
    const unsigned int cores = configNUMBER_OF_CORES;
    if(cores == 0u || cores > 2u) {
        free(tasks);
        return ESP_ERR_NOT_SUPPORTED;
    }
    for(unsigned int core = 0u; core < cores; core++) {
        TaskHandle_t handle = xTaskGetIdleTaskHandleForCore(core);
        for(UBaseType_t index = 0u; index < count; index++) {
            if(handle != NULL && tasks[index].xHandle == handle) {
                idle[core] = tasks[index].ulRunTimeCounter;
                found[core] = true;
                break;
            }
        }
    }
    free(tasks);
    for(unsigned int core = 0u; core < cores; core++) {
        if(!found[core]) return ESP_ERR_INVALID_STATE;
    }
    bool valid = diagnostics->initialized && diagnostics->core_count == cores &&
        (uint64_t)total > diagnostics->total_runtime;
    uint64_t elapsed = valid ? (uint64_t)total - diagnostics->total_runtime : 0u;
    uint16_t busy[2] = {0};
    for(unsigned int core = 0u; valid && core < cores; core++) {
        if(idle[core] < diagnostics->idle_runtime[core]) {
            valid = false;
            break;
        }
        uint64_t idle_delta = idle[core] - diagnostics->idle_runtime[core];
        if(idle_delta > elapsed) {
            // Runtime counters can be updated at different context switches.
            valid = false;
            break;
        }
        busy[core] = (uint16_t)(1000.0 * (double)(elapsed - idle_delta) / (double)elapsed);
    }
    diagnostics->total_runtime = total;
    diagnostics->core_count = (uint8_t)cores;
    diagnostics->initialized = true;
    diagnostics->interval_valid = valid;
    for(unsigned int core = 0u; core < 2u; core++) {
        diagnostics->idle_runtime[core] = idle[core];
        diagnostics->busy_permille[core] = valid ? busy[core] : 0u;
    }
    return ESP_OK;
}

// End of file.
