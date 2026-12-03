///
/// @file kct_cnc_motion.h
///
/// @brief Optional, fail-closed CNC motion interlock for single STEP pulses.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "kct_cnc_shield.h"

/// @brief Lightweight caller-owned software motion interlock.
/// @note One task owns all motion and shield operations. Do not call from another task
/// or ISR during a move; use independent hardware for emergency motor-power isolation.
/// This is not a certified safety system or a pulse-train planner.
/// External emergency-stop circuitry must cut motor power independently.
typedef struct {
    kct_cnc_shield *shield; ///< Borrowed shield; must outlive this object.
    bool direction_positive[4]; ///< Current requested direction per axis.
    bool direction_selected[4]; ///< True when an axis has a known direction.
    bool fault_latched; ///< Requires explicit acknowledgement to clear.
    bool armed; ///< Motor drivers have been explicitly enabled.
    bool hardware_cleanup_failed; ///< RMT teardown failed; reboot required before reuse.
} kct_cnc_motion;

/// @brief Bind an initialised shield and ensure its motors are disabled.
esp_err_t kct_cnc_motion_initialize(kct_cnc_motion *motion,
    kct_cnc_shield *shield);

/// @brief Release the borrowed reference after safely disabling the motors.
esp_err_t kct_cnc_motion_deinitialize(kct_cnc_motion *motion);

/// @brief Select direction for an axis and verify the corresponding limit.
/// @note Both end-stop inputs must be configured to use guarded motion.
esp_err_t kct_cnc_motion_set_direction(kct_cnc_motion *motion,
    kct_cnc_axis axis, bool positive_direction);

/// @brief Arm motor outputs only after all active axis limits are checked.
esp_err_t kct_cnc_motion_arm(kct_cnc_motion *motion);

/// @brief Verify motor state and end stops before generating a STEP pulse.
/// @details Also used internally by the hardware-timed pulse interface.
esp_err_t kct_cnc_motion_check_step(kct_cnc_motion *motion,
    kct_cnc_axis axis);

/// @brief Generate one guarded step while enforcing the selected end stop.
/// @warning STEP timing uses the shield's blocking, low-level pulse routine.
/// Accurate step trains and acceleration require a future hardware timer.
esp_err_t kct_cnc_motion_pulse(kct_cnc_motion *motion, kct_cnc_axis axis);

/// @brief Disable the drivers immediately and latch a software stop.
/// @warning An independent hardwired emergency stop is still required.
esp_err_t kct_cnc_motion_emergency_stop(kct_cnc_motion *motion);

/// @brief Clear a latched stop only after all configured limits are inactive.
/// @note The motors stay disabled until arm() is called explicitly.
esp_err_t kct_cnc_motion_clear_fault(kct_cnc_motion *motion);

/// @brief Query whether the software stop is latched.
bool kct_cnc_motion_get_fault(const kct_cnc_motion *motion);

/// @brief Run a bounded series of individually checked guarded pulses.
/// @details No allocation or worker task. The interval is a best-effort
/// software delay, not accurate hardware timing or an acceleration planner.
/// @warning Every step is checked but motor safety still requires an
/// independent physical emergency stop. This call blocks its caller.
esp_err_t kct_cnc_motion_run_steps(kct_cnc_motion *motion, kct_cnc_axis axis,
    size_t steps, uint32_t interval_microseconds);

/// @brief Run a straight XY move using integer Bresenham steps.
/// @details Use set_direction() for X/Y before arm(). Negative step counts
/// require negative directions. The acceleration ramp is symmetrical.
/// Movements are limited to 10,000 ticks and run on the calling task.
/// @warning Software timing is not suitable for safety-critical machinery.
esp_err_t kct_cnc_motion_run_line_xy(kct_cnc_motion *motion,
    int32_t x_steps, int32_t y_steps, uint32_t starting_interval_microseconds,
    uint32_t running_interval_microseconds, size_t ramp_steps);

/// @brief Generate guarded STEP pulses using the ESP32 RMT timer.
/// @details Pulse high time is set by the shield. The whole period must fit
/// within one 15-bit RMT timing word (up to 32767 microseconds). Every
/// individual step checks its end stop before transmission; this call blocks.
/// Any driver error latches a stop and disables the motors. The output is
/// returned to GPIO mode on completion.
/// @warning An independent physical emergency-stop circuit remains essential.
esp_err_t kct_cnc_motion_run_hardware_steps(kct_cnc_motion *motion,
    kct_cnc_axis axis, size_t steps, uint32_t period_microseconds);

/// @brief Run a synchronized hardware-timed straight move on X, Y, Z and A.
/// @param motion Armed interlock owned exclusively by the calling task.
/// @param signed_steps Four signed step counts in axis enum order; zero omits an axis.
/// @param starting_period_microseconds Initial whole RMT period (high plus low).
/// @param running_period_microseconds Shortest whole period; must exceed pulse high time.
/// @param ramp_steps Symmetric ramp length in coordination ticks; zero uses starting period.
/// @details Requires at least two nonzero axes and hardware RMT TX synchronization.
/// Maximum 10,000 coordination ticks. Every moving axis is checked before each tick;
/// at most one pulse per axis is outstanding. The CPU blocks on RMT completion, rather
/// than spinning on a software pulse delay. Scheduling gaps can extend actual periods.
/// No automatic software replay is attempted on any error, even on unsupported targets.
/// @warning A failed move can have partially advanced position. Re-home before retrying.
/// Use a hardwired emergency stop. RMT teardown failure requires a reboot before reuse.
esp_err_t kct_cnc_motion_run_hardware_line(kct_cnc_motion *motion,
    const int32_t signed_steps[4], uint32_t starting_period_microseconds,
    uint32_t running_period_microseconds, size_t ramp_steps);

// End of file.
