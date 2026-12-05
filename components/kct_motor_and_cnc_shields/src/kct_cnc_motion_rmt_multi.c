///
/// @file kct_cnc_motion_rmt_multi.c
///
/// @brief Synchronized guarded multi-axis RMT stepping.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <string.h>

#include "driver/gpio.h"
#include "driver/rmt_tx.h"
#include "esp_heap_caps.h"
#include "soc/soc_caps.h"

#include "kct_cnc_motion.h"

/// @brief Resources remain alive until all channels stop referring to their payloads.
typedef struct {
    rmt_channel_handle_t channels[4];
    rmt_encoder_handle_t encoders[4];
    rmt_sync_manager_handle_t synchronization;
    rmt_symbol_word_t symbols[4];
    gpio_num_t pins[4];
    kct_cnc_axis axes[4];
    uint32_t step_counts[4];
    uint32_t step_errors[4];
    bool enabled[4];
    bool pin_owned[4];
    size_t count;
} kct_cnc_motion_hardware_group;

/// @brief Stop the shared motor output before handling a failed RMT operation.
static esp_err_t kct_cnc_motion_hardware_stop(kct_cnc_motion *motion, esp_err_t result)
{
    esp_err_t stopped = kct_cnc_motion_emergency_stop(motion);
    return stopped == ESP_OK ? result : stopped;
}

/// @brief Release the group only when the driver no longer owns its payloads.
static esp_err_t kct_cnc_motion_hardware_close(kct_cnc_motion_hardware_group *group)
{
    esp_err_t result = ESP_OK;
    // Disable all channels before removing synchronization. In particular, a partially submitted
    // group must not be released to start independently.
    for(size_t index = 0u; index < group->count; index++) {
        if(group->enabled[index]) {
            esp_err_t closing = rmt_disable(group->channels[index]);
            if(closing != ESP_OK) result = closing;
            else group->enabled[index] = false;
        }
    }

    if(result != ESP_OK) {
        return result;
    }

    if(group->synchronization != NULL) {
        result = rmt_del_sync_manager(group->synchronization);
        if(result != ESP_OK) {
            return result;
        }
        group->synchronization = NULL;
    }

    for(size_t index = 0u; index < group->count; index++) {
        if(group->channels[index] != NULL) {
            esp_err_t closing = rmt_del_channel(group->channels[index]);
            if(closing != ESP_OK) {
                result = closing;
                continue;
            }
            group->channels[index] = NULL;
        }
        if(group->encoders[index] != NULL) {
            esp_err_t closing = rmt_del_encoder(group->encoders[index]);
            if(closing != ESP_OK) {
                result = closing;
            } else {
                group->encoders[index] = NULL;
            }
        }

        if(group->pin_owned[index]) {
            // Set the GPIO output latch low before switching back to GPIO mode.
            esp_err_t closing = gpio_set_level(group->pins[index], 0u);
            if(closing == ESP_OK) {
                closing = gpio_set_direction(group->pins[index], GPIO_MODE_OUTPUT);
            }
            if(closing != ESP_OK) {
                result = closing;
            } else {
                group->pin_owned[index] = false;
            }
        }
    }

    return result;
}

static esp_err_t kct_cnc_motion_hardware_open(kct_cnc_motion_hardware_group *group)
{
    const rmt_copy_encoder_config_t encoder_configuration = {};
    for(size_t index = 0u; index < group->count; index++) {
        const rmt_tx_channel_config_t configuration = {
            .gpio_num = group->pins[index],
            .clk_src = RMT_CLK_SRC_DEFAULT,
            .resolution_hz = 1000000u,
            .mem_block_symbols = SOC_RMT_MEM_WORDS_PER_CHANNEL,
            .trans_queue_depth = 1u
        };
        esp_err_t result = rmt_new_tx_channel(&configuration, &group->channels[index]);
        if(result != ESP_OK) {
            return result;
        }

        group->pin_owned[index] = true;
        result = rmt_new_copy_encoder(&encoder_configuration, &group->encoders[index]);
        if(result != ESP_OK) {
            return result;
        }

        result = rmt_enable(group->channels[index]);
        if(result != ESP_OK) {
            return result;
        }
        group->enabled[index] = true;
    }

    const rmt_sync_manager_config_t configuration = {
        .tx_channel_array = group->channels,
        .array_size = group->count
    };

    return rmt_new_sync_manager(&configuration, &group->synchronization);
}

/// @brief Generate one bounded coordination tick without busy-waiting for pulse timing.
static esp_err_t kct_cnc_motion_hardware_tick(kct_cnc_motion *motion,
    kct_cnc_motion_hardware_group *group, uint32_t ticks, uint32_t high, uint32_t period, bool restart)
{
    // Check every participating axis before admitting any pulse for this tick.
    for(size_t index = 0u; index < group->count; index++) {
        esp_err_t result = kct_cnc_motion_check_step(motion, group->axes[index]);
        if(result != ESP_OK) {
            return result;
        }
    }

    if(restart) {
        esp_err_t result = rmt_sync_reset(group->synchronization);
        if(result != ESP_OK) return result;
    }

    const rmt_transmit_config_t configuration = {
        .loop_count = 0,
        .flags = {.eot_level = 0, .queue_nonblocking = 1}
    };
    for(size_t index = 0u; index < group->count; index++) {
        group->step_errors[index] += group->step_counts[index];
        const bool step = group->step_errors[index] >= ticks;
        if(step) {
            group->step_errors[index] -= ticks;
        }
    
        // Even an idle axis must submit a same-duration, entirely low symbol,
        // otherwise the hardware synchronization manager cannot start the group.
        group->symbols[index] = (rmt_symbol_word_t) {
            .level0 = step ? 1u : 0u,
            .duration0 = high,
            .level1 = 0u,
            .duration1 = period - high
        };

        esp_err_t result = rmt_transmit(group->channels[index], group->encoders[index],
            &group->symbols[index], sizeof(group->symbols[index]), &configuration);
        if(result != ESP_OK) {
            return result;
        }
    }
    for(size_t index = 0u; index < group->count; index++) {
        // Every symbol must finish before we change the payload or check the next tick.
        esp_err_t result = rmt_tx_wait_all_done(group->channels[index], 1000);
        if(result != ESP_OK) {
            return result;
        }
    }

    return ESP_OK;
}

esp_err_t kct_cnc_motion_run_hardware_line(kct_cnc_motion *motion, const int32_t signed_steps[4],
    uint32_t starting_period_microseconds, uint32_t running_period_microseconds, size_t ramp_steps)
{
    if(motion == NULL || signed_steps == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if(motion->shield == NULL || !motion->armed || motion->fault_latched ||
        motion->hardware_cleanup_failed) {
            return ESP_ERR_INVALID_STATE;
    }
    const kct_cnc_shield_configuration *shield = &motion->shield->configuration;
    const uint32_t high = shield->step_pulse_high_microseconds;
    if(high == 0u || running_period_microseconds <= high ||
        running_period_microseconds > starting_period_microseconds ||
        starting_period_microseconds > 32767u) {
            return ESP_ERR_INVALID_ARG;
    }

    const kct_cnc_axis_configuration *axes[4] = {
        &shield->x_axis, &shield->y_axis, &shield->z_axis, &shield->a_axis
    };

    kct_cnc_motion_hardware_group initial = {0};
    uint32_t ticks = 0u;
    for(size_t axis = 0u; axis < 4u; axis++) {
        int32_t steps = signed_steps[axis];
        if(steps == 0) {
            continue;
        }

        if(steps < -10000 || steps > 10000) {
            return ESP_ERR_INVALID_ARG;
        }

        if(!axes[axis]->axis_enabled || !motion->direction_selected[axis] ||
            motion->direction_positive[axis] != (steps > 0) ||
            !GPIO_IS_VALID_OUTPUT_GPIO(axes[axis]->step_gpio_number)) {
            return ESP_ERR_INVALID_STATE;
        }

        uint32_t count = (uint32_t)(steps < 0 ? -steps : steps);
        if(count > ticks) {
            ticks = count;
        }

        size_t index = initial.count++;
        initial.axes[index] = (kct_cnc_axis)axis;
        initial.pins[index] = axes[axis]->step_gpio_number;
        initial.step_counts[index] = count;
        for(size_t prior = 0u; prior < index; prior++) {
            if(initial.pins[prior] == initial.pins[index]) return ESP_ERR_INVALID_ARG;
        }
    }

    if(initial.count < 2u) {
        return ESP_ERR_INVALID_ARG;
    }

    for(size_t index = 0u; index < initial.count; index++) {
        esp_err_t result = kct_cnc_motion_check_step(motion, initial.axes[index]);
        if(result != ESP_OK) return kct_cnc_motion_hardware_stop(motion, result);
    }

    // The RMT copy encoder can run in an ISR even when flash cache is disabled.
    kct_cnc_motion_hardware_group *group = (void *)heap_caps_malloc(sizeof(*group),
        MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if(group == NULL) {
        return kct_cnc_motion_hardware_stop(motion, ESP_ERR_NO_MEM);
    }

    *group = initial;
    esp_err_t result = kct_cnc_motion_hardware_open(group);
    if(ramp_steps > ticks / 2u) {
        ramp_steps = ticks / 2u;
    }

    const uint32_t span = starting_period_microseconds - running_period_microseconds;
    for(uint32_t tick = 0u; result == ESP_OK && tick < ticks; tick++) {
        // Bounded values: span <= 32767, progress <= 5000, so no overflow.
        uint32_t progress = tick < ticks - 1u - tick ? tick : ticks - 1u - tick;
        if(progress > ramp_steps) progress = (uint32_t)ramp_steps;
        uint32_t period = starting_period_microseconds;
        if(ramp_steps != 0u) period -= span * progress / (uint32_t)ramp_steps;
        result = kct_cnc_motion_hardware_tick(motion, group, ticks, high, period, tick != 0u);
    }

    if(result != ESP_OK) {
        result = kct_cnc_motion_hardware_stop(motion, result);
    }

    esp_err_t closing = kct_cnc_motion_hardware_close(group);
    if(closing != ESP_OK) {
        // The driver may still reference this group. Retain it rather than free a
        // live payload, and prevent rearming or discarding the fault via teardown.
        motion->hardware_cleanup_failed = true;
        return kct_cnc_motion_hardware_stop(motion, closing);
    }

    heap_caps_free((uint8_t *)group);
    return result;
}

// End of file.
