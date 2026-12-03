///
/// @file kct_cnc_motion.c
///
/// @brief Guarded step operations with explicit limits and a fault latch.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <string.h>

#include "esp_rom_sys.h"

#include "kct_cnc_motion.h"

/// @brief Return a borrowed axis definition without dynamic allocations.
static const kct_cnc_axis_configuration *kct_cnc_motion_axis(
    const kct_cnc_motion *motion, kct_cnc_axis axis)
{
    if(motion == NULL || motion->shield == NULL) {
        return NULL;
    }

    switch(axis) {
        case KCT_CNC_AXIS_X:
            return &motion->shield->configuration.x_axis;
        case KCT_CNC_AXIS_Y:
            return &motion->shield->configuration.y_axis;
        case KCT_CNC_AXIS_Z:
            return &motion->shield->configuration.z_axis;
        case KCT_CNC_AXIS_A:
            return &motion->shield->configuration.a_axis;
        default:
            return NULL;
    }
}

/// @brief Disable motor power through the existing shared ENABLE GPIO.
static esp_err_t kct_cnc_motion_latch_fault(kct_cnc_motion *motion)
{
    motion->fault_latched = true;
    motion->armed = false;
    return kct_cnc_shield_set_motors_enabled(motion->shield, false);
}

/// @brief Check both limits, distinguishing missing switches from I/O errors.
static esp_err_t kct_cnc_motion_limits(kct_cnc_motion *motion,
    kct_cnc_axis axis, bool *minimum, bool *maximum)
{
    const kct_cnc_axis_configuration *configuration =
        kct_cnc_motion_axis(motion, axis);

    if(configuration == NULL || !configuration->axis_enabled ||
        configuration->minimum_limit_gpio_number == GPIO_NUM_NC ||
        configuration->maximum_limit_gpio_number == GPIO_NUM_NC) {
        return ESP_ERR_NOT_SUPPORTED;
    }

    esp_err_t result = kct_cnc_shield_read_minimum_limit(
        motion->shield, axis, minimum);

    if(result == ESP_OK) {
        result = kct_cnc_shield_read_maximum_limit(
            motion->shield, axis, maximum);
    }

    return result;
}

esp_err_t kct_cnc_motion_initialize(kct_cnc_motion *motion,
    kct_cnc_shield *shield)
{
    if(motion == NULL || shield == NULL || !shield->initialized) {
        return ESP_ERR_INVALID_ARG;
    }

    if(motion->shield != NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    esp_err_t result = kct_cnc_shield_set_motors_enabled(shield, false);
    if(result != ESP_OK) {
        return result;
    }

    *motion = (kct_cnc_motion){0};
    motion->shield = shield;
    return ESP_OK;
}

esp_err_t kct_cnc_motion_deinitialize(kct_cnc_motion *motion)
{
    if(motion == NULL || motion->shield == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    esp_err_t result = kct_cnc_motion_latch_fault(motion);
    if(result == ESP_OK && motion->hardware_cleanup_failed) {
        // Do not forget a hardware resource that may still own STEP outputs.
        return ESP_ERR_INVALID_STATE;
    }
    if(result == ESP_OK) {
        *motion = (kct_cnc_motion){0};
    }

    return result;
}

esp_err_t kct_cnc_motion_set_direction(kct_cnc_motion *motion,
    kct_cnc_axis axis, bool positive_direction)
{
    if(motion == NULL || motion->shield == NULL || motion->fault_latched ||
        motion->armed) {
        return ESP_ERR_INVALID_STATE;
    }

    bool minimum = false;
    bool maximum = false;
    esp_err_t result = kct_cnc_motion_limits(motion, axis,
        &minimum, &maximum);

    if(result != ESP_OK || (positive_direction ? maximum : minimum)) {
        kct_cnc_motion_latch_fault(motion);
        return result == ESP_OK ? ESP_ERR_INVALID_STATE : result;
    }

    result = kct_cnc_shield_set_axis_direction(motion->shield, axis,
        positive_direction);

    if(result != ESP_OK) {
        kct_cnc_motion_latch_fault(motion);
        return result;
    }

    motion->direction_positive[axis] = positive_direction;
    motion->direction_selected[axis] = true;

    return ESP_OK;
}

esp_err_t kct_cnc_motion_arm(kct_cnc_motion *motion)
{
    if(motion == NULL || motion->shield == NULL || motion->fault_latched ||
        motion->hardware_cleanup_failed || motion->armed) {
        return ESP_ERR_INVALID_STATE;
    }

    bool any_selected = false;

    for(int index = KCT_CNC_AXIS_X; index <= KCT_CNC_AXIS_A; index++) {
        const kct_cnc_axis_configuration *axis = kct_cnc_motion_axis(motion,
            index);

        if(axis == NULL || !axis->axis_enabled) {
            continue;
        }

        if(!motion->direction_selected[index]) {
            return ESP_ERR_INVALID_STATE;
        }

        bool minimum = false;
        bool maximum = false;
        esp_err_t result = kct_cnc_motion_limits(motion, index,
            &minimum, &maximum);

        if(result != ESP_OK ||
            (motion->direction_positive[index] ? maximum : minimum)) {
            kct_cnc_motion_latch_fault(motion);
            return result == ESP_OK ? ESP_ERR_INVALID_STATE : result;
        }

        any_selected = true;
    }

    if(!any_selected) {
        return ESP_ERR_INVALID_STATE;
    }

    esp_err_t result = kct_cnc_shield_set_motors_enabled(motion->shield,
        true);

    if(result != ESP_OK) {
        kct_cnc_motion_latch_fault(motion);
        return result;
    }

    motion->armed = true;

    return ESP_OK;
}

/// @brief Verify the interlock before a software or hardware STEP pulse.
/// @details Checking limits is never skipped, even with timed hardware pulses.
esp_err_t kct_cnc_motion_check_step(kct_cnc_motion *motion,
    kct_cnc_axis axis)
{
    if(motion == NULL || motion->shield == NULL || !motion->armed ||
        motion->fault_latched || axis < KCT_CNC_AXIS_X ||
        axis > KCT_CNC_AXIS_A || !motion->direction_selected[axis]) {
        return ESP_ERR_INVALID_STATE;
    }

    bool minimum = false;
    bool maximum = false;
    esp_err_t result = kct_cnc_motion_limits(motion, axis,
        &minimum, &maximum);

    if(result != ESP_OK ||
        (motion->direction_positive[axis] ? maximum : minimum)) {
        kct_cnc_motion_latch_fault(motion);
        return result == ESP_OK ? ESP_ERR_INVALID_STATE : result;
    }

    return ESP_OK;
}

esp_err_t kct_cnc_motion_pulse(kct_cnc_motion *motion, kct_cnc_axis axis)
{
    esp_err_t result = kct_cnc_motion_check_step(motion, axis);
    if(result != ESP_OK) {
        return result;
    }
    result = kct_cnc_shield_pulse_axis(motion->shield, axis);
    if(result != ESP_OK) {
        kct_cnc_motion_latch_fault(motion);
    }

    return result;
}

esp_err_t kct_cnc_motion_emergency_stop(kct_cnc_motion *motion)
{
    if(motion == NULL || motion->shield == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    return kct_cnc_motion_latch_fault(motion);
}

esp_err_t kct_cnc_motion_clear_fault(kct_cnc_motion *motion)
{
    if(motion == NULL || motion->shield == NULL || motion->armed ||
        motion->hardware_cleanup_failed) {
        return ESP_ERR_INVALID_STATE;
    }

    for(int index = KCT_CNC_AXIS_X; index <= KCT_CNC_AXIS_A; index++) {
        const kct_cnc_axis_configuration *axis = kct_cnc_motion_axis(motion,
            index);

        if(axis == NULL || !axis->axis_enabled) {
            continue;
        }

        bool minimum = false;
        bool maximum = false;
        esp_err_t result = kct_cnc_motion_limits(motion, index,
            &minimum, &maximum);
        if(result != ESP_OK || minimum || maximum) {
            return result == ESP_OK ? ESP_ERR_INVALID_STATE : result;
        }
    }

    // Clear the software latch, never enable outputs as a side effect.
    motion->fault_latched = false;
    memset(motion->direction_selected, 0,
        sizeof(motion->direction_selected));

    return ESP_OK;
}

bool kct_cnc_motion_get_fault(const kct_cnc_motion *motion)
{
    return motion != NULL && motion->fault_latched;
}

/// @brief Recheck the selected end stop before each bounded software step.
esp_err_t kct_cnc_motion_run_steps(kct_cnc_motion *motion,
    kct_cnc_axis axis,
    size_t steps,
    uint32_t interval_microseconds)
{
    // Limit each blocking call so an erroneous request cannot run forever.
    if(steps == 0u || steps > 10000u ||
        interval_microseconds > 1000000u) {
        return ESP_ERR_INVALID_ARG;
    }

    for(size_t step = 0u; step < steps; step++) {
        esp_err_t result = kct_cnc_motion_pulse(motion, axis);

        if(result != ESP_OK) {
            return result;
        }

        if(step + 1u < steps && interval_microseconds != 0u) {
            esp_rom_delay_us(interval_microseconds);
        }
    }

    return ESP_OK;
}

/// @brief Use integer line stepping, with a simple acceleration ramp.
/// @details STEP outputs are checked individually. The time between ticks is
/// best effort on the CPU; use hardware-timed steps for one-axis accuracy.
esp_err_t kct_cnc_motion_run_line_xy(kct_cnc_motion *motion,
    int32_t x_steps, int32_t y_steps, uint32_t starting_interval_microseconds,
    uint32_t running_interval_microseconds, size_t ramp_steps)
{
    // Avoid signed overflow and keep every blocking movement bounded.
    if(x_steps == INT32_MIN || y_steps == INT32_MIN ||
        starting_interval_microseconds > 1000000u ||
        running_interval_microseconds > starting_interval_microseconds ||
        running_interval_microseconds == 0u) {
        return ESP_ERR_INVALID_ARG;
    }

    uint32_t x_count = x_steps < 0 ? (uint32_t)(-x_steps) :
        (uint32_t)x_steps;
    uint32_t y_count = y_steps < 0 ? (uint32_t)(-y_steps) :
        (uint32_t)y_steps;
    const uint32_t ticks = x_count > y_count ? x_count : y_count;
    if(ticks == 0u || ticks > 10000u || motion == NULL ||
        motion->shield == NULL || !motion->armed || motion->fault_latched) {
        return ticks == 0u || ticks > 10000u ? ESP_ERR_INVALID_ARG :
            ESP_ERR_INVALID_STATE;
    }

    if((x_count != 0u && (!motion->direction_selected[KCT_CNC_AXIS_X] ||
        motion->direction_positive[KCT_CNC_AXIS_X] != (x_steps > 0))) ||
       (y_count != 0u && (!motion->direction_selected[KCT_CNC_AXIS_Y] ||
        motion->direction_positive[KCT_CNC_AXIS_Y] != (y_steps > 0)))) {
        return ESP_ERR_INVALID_STATE;
    }

    if(ramp_steps > ticks / 2u) {
        ramp_steps = ticks / 2u;
    }

    // Advance the triangular interval profile by an integer quotient
    // and a carried remainder. Division happens once, not on every tick.
    const uint32_t interval_span = starting_interval_microseconds -
        running_interval_microseconds;
    const uint32_t ramp_quotient = ramp_steps != 0u ?
        interval_span / ramp_steps : 0u;
    const uint32_t ramp_remainder = ramp_steps != 0u ?
        interval_span % ramp_steps : 0u;
    uint32_t ramp_base = starting_interval_microseconds;
    size_t ramp_fraction = 0u;
    size_t last_progress = 0u;
    uint32_t x_error = 0u;
    uint32_t y_error = 0u;
    for(uint32_t tick = 0u; tick < ticks; tick++) {
        x_error += x_count;
        if(x_error >= ticks) {
            esp_err_t result = kct_cnc_motion_pulse(motion, KCT_CNC_AXIS_X);
            if(result != ESP_OK) {
                return result;
            }
            x_error -= ticks;
        }

        y_error += y_count;
        if(y_error >= ticks) {
            esp_err_t result = kct_cnc_motion_pulse(motion, KCT_CNC_AXIS_Y);
            if(result != ESP_OK) {
                return result;
            }
            y_error -= ticks;
        }

        if(tick + 1u < ticks) {
            size_t progress = tick < ticks - 1u - tick ?
                tick : ticks - 1u - tick;
            if(progress > ramp_steps) {
                progress = ramp_steps;
            }

            // Preserve exactly the old floor-division profile using
            // quotient/remainder updates while walking up or down the ramp.
            // progress changes by at most one between adjacent ticks.
            if(progress > last_progress) {
                ramp_base -= ramp_quotient;
                ramp_fraction += ramp_remainder;
                if(ramp_fraction >= ramp_steps) {
                    ramp_base--;
                    ramp_fraction -= ramp_steps;
                }
            } else if(progress < last_progress) {
                ramp_base += ramp_quotient;
                if(ramp_fraction < ramp_remainder) {
                    ramp_base++;
                    ramp_fraction += ramp_steps;
                }
                ramp_fraction -= ramp_remainder;
            }
            last_progress = progress;
            esp_rom_delay_us(ramp_base - (ramp_fraction != 0u));
        }
    }

    return ESP_OK;
}

// End of file.
