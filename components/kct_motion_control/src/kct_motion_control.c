///
/// @file kct_motion_control.c
///
/// @brief Fixed-memory joint planning, timed updates and safe stop requests.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include "kct_resource_configuration.h"

#include <stdlib.h>
#include <string.h>

#include "kct_motion_control.h"
#include "kct_motion_internal.h"

/// @brief Keep an integer position within its configured joint limits.
static bool kct_motion_within_limits(const kct_motion_control *control,
    size_t index, int32_t value)
{
    return value >= control->joints[index].minimum_millidegrees &&
        value <= control->joints[index].maximum_millidegrees;
}

/// @brief Clear a planned movement without changing the motor output.
static void kct_motion_discard_movements(kct_motion_control *control)
{
    // The queue owns no external memory. Clearing its counters makes
    // every old movement unreachable without a separate free operation.
    control->queue_head = 0;
    control->queue_count = 0;
    control->segment_active = false;
}

/// @brief Remember a fault before asking the drive to remove motor power.
static esp_err_t kct_motion_latch_fault(kct_motion_control *control,
    esp_err_t reason)
{
    // Latch the fault first, so no later call can accept another move.
    // Software cannot guarantee power removal if the driver fails.
    control->state = KCT_MOTION_STATE_FAULT;
    control->calibrated = false;
    control->clock_started = false;
    kct_motion_discard_movements(control);

    // A failed driver disable stays a fault. Never claim power is off.
    esp_err_t disable_result = control->disable_drives();
    return reason == ESP_OK ? disable_result : reason;
}

/// @brief Return the end of the last queued or running movement.
static const int32_t *kct_motion_last_pose(const kct_motion_control *control)
{
    // New moves are relative to the end of the existing plan, not
    // the joint position partway through a running move.
    if(control->queue_count > 0) {
        size_t last = (control->queue_head + control->queue_count - 1u) %
            control->queue_capacity;
        return control->queue[last].destination_millidegrees;
    }
    if(control->segment_active) {
        return control->active_segment.destination_millidegrees;
    }

    return control->current_millidegrees;
}

/// @brief Check the complete segment with bounded integer arithmetic.
/// @details The quintic curve reaches 1.875 times average speed and at
/// most 5.774 times distance over time squared for acceleration.
/// The integer acceleration factor 5.774 is deliberately rounded up.
/// This can reject a borderline move but cannot approve an unsafe one.
/// This shared check is also used for both halves of a biped step.
esp_err_t kct_motion_validate_segment(const kct_motion_control *control,
    const int32_t *start, const int32_t *destination,
    uint32_t duration_milliseconds)
{
    if(control == NULL || start == NULL || destination == NULL ||
        duration_milliseconds < 20u ||
            duration_milliseconds > KCT_MOTION_MAX_DURATION_MILLISECONDS) {
        return ESP_ERR_INVALID_ARG;
    }

    for(size_t index = 0; index < control->joint_count; index++) {
        int32_t from = start[index];
        int32_t to = destination[index];
        if(!kct_motion_within_limits(control, index, from) ||
            !kct_motion_within_limits(control, index, to)) {
            return ESP_ERR_INVALID_ARG;
        }

        // Work with the exact integer endpoints. There is no rounding
        // ambiguity between the public API and the motion scheduler.
        int64_t change = (int64_t)to - (int64_t)from;
        if(change < 0) {
            change = -change;
        }
        if(change == 0) {
            continue;
        }

        // The peak quintic velocity is 1.875 times the mean velocity.
        // The peak acceleration factor 5.774 is conservatively rounded
        // above its exact value. These products fit signed 64-bit integers
        // within the documented joint bounds and maximum duration.
        int64_t speed = control->joints[index]
            .maximum_speed_millidegrees_per_second;
        int64_t acceleration = control->joints[index]
            .maximum_acceleration_millidegrees_per_second_squared;
        int64_t time = duration_milliseconds;
        if(speed <= 0 || acceleration <= 0 ||
            15 * change * 1000 > 8 * speed * time ||
            5774 * change * 1000 > acceleration * time * time) {
            return ESP_ERR_INVALID_ARG;
        }
    }

    return ESP_OK;
}

/// @brief Calculate the quintic fraction with 20 binary decimal places.
/// @details All intermediate products fit signed 64-bit integers. At the
/// deadline the function returns the exact final fraction, not a rounded
/// value. This function performs no heap allocation or floating maths.
static uint32_t kct_motion_smooth_fraction(uint32_t elapsed,
    uint32_t duration, uint64_t reciprocal)
{
    const uint32_t scale = 1048576u;
    if(elapsed >= duration) {
        return scale;
    }
    // reciprocal = floor(2^40 / duration). For elapsed < duration,
    // the product is below 2^40 and the candidate is at most one low.
    uint64_t time = ((uint64_t)elapsed * reciprocal) >> 20u;
    if((time + 1u) * duration <= ((uint64_t)elapsed << 20u)) time++;
    uint64_t squared = (time * time) >> 20u;
    uint64_t cubed = (squared * time) >> 20u;
    int64_t bracket = 10 * (int64_t)scale - 15 * (int64_t)time +
        6 * (int64_t)squared;
    int64_t fraction = (int64_t)cubed * bracket / scale;
    if(fraction < 0) {
        return 0u;
    }

    if(fraction > scale) {
        return scale;
    }

    return (uint32_t)fraction;
}

/// @brief Interpolate one angle without floating-point arithmetic.
/// @details Signed rounding is symmetric for forward and reverse moves.
static int32_t kct_motion_interpolate(int32_t start, int32_t finish,
    uint32_t fraction)
{
    const int64_t scale = 1048576;
    int64_t distance = (int64_t)finish - (int64_t)start;
    int64_t product = distance * (int64_t)fraction;
    int64_t change = product >= 0 ? (product + scale / 2) / scale :
        -((-product + scale / 2) / scale);

    return (int32_t)((int64_t)start + change);
}

/// @brief Add a completely checked segment to the fixed-size queue.
static esp_err_t kct_motion_enqueue(kct_motion_control *control,
    const int32_t *destination, uint32_t duration_milliseconds,
    bool check_support, kct_motion_support required_support)
{
    if(control->state != KCT_MOTION_STATE_READY &&
        control->state != KCT_MOTION_STATE_MOVING) {
        return ESP_ERR_INVALID_STATE;
    }

    if(control->queue_count >= control->queue_capacity) {
        return ESP_ERR_NO_MEM;
    }

    esp_err_t result = kct_motion_validate_segment(control,
        kct_motion_last_pose(control), destination, duration_milliseconds);
    if(result != ESP_OK) {
        return result;
    }

    // The queue is a ring buffer: it cannot grow or allocate memory
    // during a timed movement. It is written only after validation.
    size_t tail = (control->queue_head + control->queue_count) %
        control->queue_capacity;
    kct_motion_segment *segment = &control->queue[tail];
    memcpy(segment->destination_millidegrees, destination,
        control->joint_count * sizeof(int32_t));
    segment->duration_milliseconds = duration_milliseconds;
    segment->required_support = required_support;
    segment->check_support = check_support;
    segment->discrete_step_movement = false;
    segment->signed_steps = 0;
    segment->step_joint_index = 0u;
    control->queue_count++;

    return ESP_OK;
}

/// @brief Copy the latest planned position to a caller-owned buffer.
static void kct_motion_copy_last(const kct_motion_control *control,
    int32_t *destination)
{
    memcpy(destination, kct_motion_last_pose(control),
        control->joint_count * sizeof(int32_t));
}

esp_err_t kct_motion_control_initialize(kct_motion_control *control,
    const kct_motion_joint_configuration *joints, size_t joint_count,
    kct_motion_write_joint write_joint,
    kct_motion_enable_drives enable_drives,
    kct_motion_disable_drives disable_drives)
{
    return kct_motion_control_initialize_with_queue_capacity(control, joints,
        joint_count, write_joint, enable_drives, disable_drives,
        KCT_MOTION_DEFAULT_QUEUE_CAPACITY);
}

esp_err_t kct_motion_control_initialize_with_queue_capacity(
    kct_motion_control *control,
    const kct_motion_joint_configuration *joints, size_t joint_count,
    kct_motion_write_joint write_joint,
    kct_motion_enable_drives enable_drives,
    kct_motion_disable_drives disable_drives, size_t queue_capacity)
{
    if(control == NULL || joints == NULL || write_joint == NULL ||
        enable_drives == NULL || disable_drives == NULL || joint_count == 0 ||
        joint_count > KCT_MOTION_MAX_JOINTS || queue_capacity < 2u ||
        queue_capacity > KCT_MOTION_QUEUE_LENGTH) {
        return ESP_ERR_INVALID_ARG;
    }

    if(control->state != KCT_MOTION_STATE_UNINITIALISED) {
        return ESP_ERR_INVALID_STATE;
    }

    // Validate all limits in their final integer units before touching
    // the drives. The bounded values also keep validation products safe.
    for(size_t index = 0; index < joint_count; index++) {
        const kct_motion_joint_configuration *joint = &joints[index];
        if(joint->minimum_millidegrees >= joint->maximum_millidegrees ||
            joint->minimum_millidegrees < -1000000000 ||
            joint->maximum_millidegrees > 1000000000 ||
            joint->maximum_speed_millidegrees_per_second <= 0 ||
            joint->maximum_speed_millidegrees_per_second > 1000000000 ||
            joint->maximum_acceleration_millidegrees_per_second_squared <= 0 ||
            joint->maximum_acceleration_millidegrees_per_second_squared >
                1000000000 ||
            joint->permitted_tracking_error_millidegrees < 0 ||
            joint->part < KCT_MOTION_PART_HAND ||
            joint->part > KCT_MOTION_PART_BODY ||
            joint->side < KCT_MOTION_SIDE_CENTRE ||
            joint->side > KCT_MOTION_SIDE_BOTH ||
            joint->location < KCT_MOTION_JOINT_UNSPECIFIED ||
            joint->location > KCT_MOTION_JOINT_TOE) {
            return ESP_ERR_INVALID_ARG;
        }
    }

    // Lay out every aligned segment first, followed by the joint records
    // and joint-count-sized position arrays (three working, one active,
    // and the requested number of queued poses). One allocation is needed.
    const size_t segments = queue_capacity;
    const size_t header_bytes = segments * sizeof(kct_motion_segment);
    const size_t joint_bytes = joint_count *
        sizeof(kct_motion_joint_configuration);
    const size_t positions = 4u + segments;
    const size_t angles_bytes = joint_count * positions * sizeof(int32_t);
    uint8_t *storage = calloc(1u, header_bytes + joint_bytes +
        angles_bytes);
    if(storage == NULL) {
        return ESP_ERR_NO_MEM;
    }
    // Do not commit or change the controller if disabling the driver fails.
    esp_err_t result = disable_drives();
    if(result != ESP_OK) {
        free(storage);
        return result;
    }

    *control = (kct_motion_control){0};
    control->storage = storage;
    control->queue = (kct_motion_segment *)storage;
    control->queue_capacity = segments;
    control->joints = (kct_motion_joint_configuration *)(storage +
        header_bytes);
    int32_t *angles = (int32_t *)(storage + header_bytes + joint_bytes);
    control->current_millidegrees = angles;
    angles += joint_count;
    control->start_millidegrees = angles;
    angles += joint_count;
    control->target_millidegrees = angles;
    angles += joint_count;
    control->active_segment.destination_millidegrees = angles;
    angles += joint_count;
    for(size_t index = 0u; index < segments; index++) {
        control->queue[index].destination_millidegrees = angles;
        angles += joint_count;
    }
    memcpy(control->joints, joints, joint_bytes);
    control->joint_count = joint_count;

    control->write_joint = write_joint;
    control->enable_drives = enable_drives;
    control->disable_drives = disable_drives;
    control->maximum_tick_gap_milliseconds = KCT_MOTION_DEFAULT_WATCHDOG_MILLISECONDS;
    control->step_rate_steps_per_second = 2u;
    control->state = KCT_MOTION_STATE_NEEDS_POSITION;

    return ESP_OK;
}

esp_err_t kct_motion_control_set_feedback(kct_motion_control *control,
    kct_motion_read_joint read_joint,
    kct_motion_read_support read_support)
{
    if(control == NULL ||
        (control->state != KCT_MOTION_STATE_NEEDS_POSITION &&
        control->state != KCT_MOTION_STATE_DISARMED)) {
        return ESP_ERR_INVALID_STATE;
    }

    // Sensor callbacks are optional. No sensor is polled here.
    // The same application task calls them during later updates.
    control->read_joint = read_joint;
    control->read_support = read_support;

    return ESP_OK;
}

esp_err_t kct_motion_control_set_watchdog(kct_motion_control *control,
    uint32_t maximum_gap_milliseconds)
{
    if(control == NULL || maximum_gap_milliseconds < 2u ||
        maximum_gap_milliseconds > 1000u ||
        (control->state != KCT_MOTION_STATE_NEEDS_POSITION &&
        control->state != KCT_MOTION_STATE_DISARMED)) {
        return ESP_ERR_INVALID_ARG;
    }

    control->maximum_tick_gap_milliseconds = maximum_gap_milliseconds;

    return ESP_OK;
}

esp_err_t kct_motion_control_set_current_pose(kct_motion_control *control,
    const int32_t *measured_millidegrees, size_t count)
{
    if(control == NULL || measured_millidegrees == NULL ||
        count != control->joint_count ||
        (control->state != KCT_MOTION_STATE_NEEDS_POSITION &&
        control->state != KCT_MOTION_STATE_DISARMED)) {
        return ESP_ERR_INVALID_STATE;
    }

    for(size_t index = 0; index < count; index++) {
        if(!kct_motion_within_limits(control, index,
                measured_millidegrees[index])) {
            return ESP_ERR_INVALID_ARG;
        }
    }

    // These positions must come from an independent calibration. The
    // controller never guesses the physical starting position.
    memcpy(control->current_millidegrees, measured_millidegrees,
        count * sizeof(int32_t));
    control->calibrated = true;
    control->state = KCT_MOTION_STATE_DISARMED;

    return ESP_OK;
}

esp_err_t kct_motion_control_arm(kct_motion_control *control)
{
    if(control == NULL || control->state != KCT_MOTION_STATE_DISARMED ||
        !control->calibrated) {
        return ESP_ERR_INVALID_STATE;
    }

    // If feedback is installed, check the starting positions before arming.
    if(control->read_joint != NULL) {
        for(size_t index = 0; index < control->joint_count; index++) {
            int32_t actual = 0;
            esp_err_t result = control->read_joint(index, &actual);
            int64_t difference = (int64_t)actual -
                control->current_millidegrees[index];
            if(difference < 0) {
                difference = -difference;
            }
            if(result != ESP_OK ||
                !kct_motion_within_limits(control, index, actual) ||
                (control->joints[index]
                    .permitted_tracking_error_millidegrees > 0 &&
                    difference > control->joints[index]
                    .permitted_tracking_error_millidegrees)) {
                return kct_motion_latch_fault(control, ESP_ERR_INVALID_STATE);
            }
        }
    }

    // Energise only after limits and any installed feedback pass.
    // An enable failure is treated as a stop-worthy fault.
    esp_err_t result = control->enable_drives();
    if(result != ESP_OK) {
        return kct_motion_latch_fault(control, result);
    }

    control->state = KCT_MOTION_STATE_READY;
    control->clock_started = false;

    return ESP_OK;
}

esp_err_t kct_motion_control_disarm(kct_motion_control *control)
{
    if(control == NULL ||
        control->state == KCT_MOTION_STATE_UNINITIALISED ||
        control->state == KCT_MOTION_STATE_FAULT) {
        return ESP_ERR_INVALID_STATE;
    }

    // Do not claim to be disarmed when the driver refuses to stop.
    esp_err_t result = control->disable_drives();
    if(result != ESP_OK) {
        return kct_motion_latch_fault(control, result);
    }

    kct_motion_discard_movements(control);
    control->clock_started = false;
    control->state = control->calibrated ? KCT_MOTION_STATE_DISARMED :
        KCT_MOTION_STATE_NEEDS_POSITION;

    return ESP_OK;
}

esp_err_t kct_motion_control_emergency_stop(kct_motion_control *control)
{
    if(control == NULL ||
        control->state == KCT_MOTION_STATE_UNINITIALISED) {
        return ESP_ERR_INVALID_STATE;
    }

    return kct_motion_latch_fault(control, ESP_OK);
}

esp_err_t kct_motion_control_clear_fault(kct_motion_control *control)
{
    if(control == NULL || control->state != KCT_MOTION_STATE_FAULT) {
        return ESP_ERR_INVALID_STATE;
    }

    esp_err_t result = control->disable_drives();
    if(result == ESP_OK) {
        kct_motion_discard_movements(control);
        control->clock_started = false;
        control->calibrated = false;
        control->state = KCT_MOTION_STATE_NEEDS_POSITION;
    }

    return result;
}

esp_err_t kct_motion_control_move_pose(kct_motion_control *control,
    const int32_t *destination_millidegrees, size_t count,
    uint32_t duration_milliseconds)
{
    if(control == NULL || destination_millidegrees == NULL ||
        count != control->joint_count) {
        return ESP_ERR_INVALID_ARG;
    }

    return kct_motion_enqueue(control, destination_millidegrees,
        duration_milliseconds, false, KCT_MOTION_SUPPORT_NONE);
}

esp_err_t kct_motion_control_move_joint(kct_motion_control *control,
    size_t joint, int32_t destination_millidegrees,
    uint32_t duration_milliseconds)
{
    if(control == NULL || joint >= control->joint_count) {
        return ESP_ERR_INVALID_ARG;
    }

    // Keep the remaining joints at their latest planned targets.
    // A one-joint command must not interrupt a queued body pose.
    int32_t destination[KCT_MOTION_MAX_JOINTS];
    kct_motion_copy_last(control, destination);
    destination[joint] = destination_millidegrees;
    return kct_motion_control_move_pose(control, destination,
        control->joint_count, duration_milliseconds);
}

/// @brief Confirm that a discrete rate respects the joint safety limits.
/// @details A rate also needs sufficient acceleration from rest over the
/// first complete step. Physical motor drivers remain responsible for
/// waveform timing and their own finer acceleration constraints.
static bool kct_motion_step_rate_valid(const kct_motion_control *control,
    size_t joint, uint32_t speed)
{
    if(joint >= control->joint_count ||
        speed < KCT_MOTION_MIN_STEP_SPEED ||
        speed > KCT_MOTION_MAX_STEP_SPEED) {
        return false;
    }

    int64_t speed_millidegrees_s =
        (int64_t)KCT_MOTION_STEP_MILLIDEGREES * speed;
    int64_t acceleration_millidegrees_s2 =
        speed_millidegrees_s * speed;
    return speed_millidegrees_s <=
        control->joints[joint].maximum_speed_millidegrees_per_second &&
        acceleration_millidegrees_s2 <=
        control->joints[joint].maximum_acceleration_millidegrees_per_second_squared;
}

esp_err_t kct_motion_control_set_step_speed(kct_motion_control *control,
    uint32_t steps_per_second)
{
    if(control == NULL ||
        control->state == KCT_MOTION_STATE_UNINITIALISED ||
        control->state == KCT_MOTION_STATE_FAULT ||
        steps_per_second < KCT_MOTION_MIN_STEP_SPEED ||
        steps_per_second > KCT_MOTION_MAX_STEP_SPEED) {
        return ESP_ERR_INVALID_ARG;
    }

    if(control->segment_active &&
        control->active_segment.discrete_step_movement &&
        !kct_motion_step_rate_valid(control,
            control->active_segment.step_joint_index, steps_per_second)) {
        return ESP_ERR_INVALID_ARG;
    }

    for(size_t offset = 0; offset < control->queue_count; offset++) {
        size_t index = (control->queue_head + offset) %
            control->queue_capacity;
        if(control->queue[index].discrete_step_movement &&
            !kct_motion_step_rate_valid(control,
                control->queue[index].step_joint_index, steps_per_second)) {
            return ESP_ERR_INVALID_ARG;
        }
    }

    control->step_rate_steps_per_second = steps_per_second;

    return ESP_OK;
}

esp_err_t kct_motion_control_move_joint_steps(
    kct_motion_control *control, size_t joint, int32_t signed_steps)
{
    if(control == NULL || joint >= control->joint_count ||
        signed_steps == 0 || signed_steps < -10000 ||
        signed_steps > 10000 ||
        (control->state != KCT_MOTION_STATE_READY &&
        control->state != KCT_MOTION_STATE_MOVING)) {
        return ESP_ERR_INVALID_ARG;
    }

    if(control->queue_count >= control->queue_capacity) {
        return ESP_ERR_NO_MEM;
    }

    if(!kct_motion_step_rate_valid(control, joint,
        control->step_rate_steps_per_second)) {
        return ESP_ERR_INVALID_ARG;
    }

    int32_t destination[KCT_MOTION_MAX_JOINTS] = {0};
    kct_motion_copy_last(control, destination);
    int32_t from = destination[joint];
    int64_t target = (int64_t)from +
        (int64_t)signed_steps * KCT_MOTION_STEP_MILLIDEGREES;
    if(target < control->joints[joint].minimum_millidegrees ||
        target > control->joints[joint].maximum_millidegrees ||
        target < INT32_MIN || target > INT32_MAX) {
        return ESP_ERR_INVALID_ARG;
    }
    destination[joint] = (int32_t)target;
    size_t tail = (control->queue_head + control->queue_count) %
        control->queue_capacity;
    kct_motion_segment *segment = &control->queue[tail];
    // Reset metadata without discarding the slot's owned pose buffer.
    segment->duration_milliseconds = 0u;
    segment->required_support = KCT_MOTION_SUPPORT_NONE;
    segment->check_support = false;
    memcpy(segment->destination_millidegrees, destination,
        control->joint_count * sizeof(int32_t));
    segment->discrete_step_movement = true;
    segment->step_joint_index = joint;
    segment->signed_steps = signed_steps;
    control->queue_count++;

    return ESP_OK;
}

esp_err_t kct_motion_control_move_part(kct_motion_control *control,
    kct_motion_part part, kct_motion_side side,
    const int32_t *destination_millidegrees, size_t count,
    uint32_t duration_milliseconds)
{
    if(control == NULL || destination_millidegrees == NULL ||
        part < KCT_MOTION_PART_HAND || part > KCT_MOTION_PART_BODY ||
        side < KCT_MOTION_SIDE_CENTRE || side > KCT_MOTION_SIDE_BOTH) {
        return ESP_ERR_INVALID_ARG;
    }

    int32_t destination[KCT_MOTION_MAX_JOINTS];
    kct_motion_copy_last(control, destination);
    size_t used = 0;

    // Match configured joints in their original order. This allows
    // a simple hand or arm request without a second index table.
    for(size_t index = 0; index < control->joint_count; index++) {
        if((part == KCT_MOTION_PART_BODY ||
            control->joints[index].part == part) &&
            (side == KCT_MOTION_SIDE_BOTH ||
            control->joints[index].side == side)) {
            if(used >= count) {
                return ESP_ERR_INVALID_ARG;
            }
            destination[index] = destination_millidegrees[used++];
        }
    }

    if(used == 0 || used != count) {
        return ESP_ERR_INVALID_ARG;
    }

    return kct_motion_control_move_pose(control, destination,
        control->joint_count, duration_milliseconds);
}

/// @brief Read expected support before and during a biped movement.
static esp_err_t kct_motion_check_support(kct_motion_control *control,
    kct_motion_support required)
{
    if(control->read_support == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    kct_motion_support actual = KCT_MOTION_SUPPORT_NONE;
    esp_err_t result = control->read_support(&actual);
    if(result != ESP_OK || (actual != required &&
        actual != KCT_MOTION_SUPPORT_BOTH)) {
        return ESP_ERR_INVALID_STATE;
    }

    return ESP_OK;
}

/// @brief Check the optional angle sensor against the last command.
static esp_err_t kct_motion_check_feedback(kct_motion_control *control)
{
    if(control->read_joint == NULL) {
        return ESP_OK;
    }

    for(size_t index = 0; index < control->joint_count; index++) {
        int32_t actual = 0;
        esp_err_t result = control->read_joint(index, &actual);
        if(result != ESP_OK ||
            !kct_motion_within_limits(control, index, actual)) {
            return ESP_ERR_INVALID_STATE;
        }

        int32_t tolerance = control->joints[index]
            .permitted_tracking_error_millidegrees;
        int64_t difference = (int64_t)actual -
            control->current_millidegrees[index];
        if(difference < 0) {
            difference = -difference;
        }
        if(tolerance > 0 && difference > tolerance) {
            return ESP_ERR_INVALID_STATE;
        }
    }

    return ESP_OK;
}

esp_err_t kct_motion_control_update(kct_motion_control *control,
    uint32_t now_milliseconds)
{
    if(control == NULL ||
        (control->state != KCT_MOTION_STATE_READY &&
        control->state != KCT_MOTION_STATE_MOVING) || control->updating) {
        return ESP_ERR_INVALID_STATE;
    }
    control->updating = true;

    // Subtraction on an unsigned clock works across the 49-day wraparound.
    if(control->clock_started &&
        (uint32_t)(now_milliseconds - control->last_update_milliseconds) >
            control->maximum_tick_gap_milliseconds) {
        control->updating = false;
        return kct_motion_latch_fault(control, ESP_ERR_TIMEOUT);
    }
    control->clock_started = true;
    control->last_update_milliseconds = now_milliseconds;

    // Start one queued move at the next update. All joints share
    // this start time, which keeps their trajectories in step.
    if(!control->segment_active && control->queue_count > 0) {
        // The queue ring may reuse this slot while its movement is active.
        // Copy the pose into separate active storage before releasing it.
        int32_t *active_pose = control->active_segment.destination_millidegrees;
        control->active_segment = control->queue[control->queue_head];
        control->active_segment.destination_millidegrees = active_pose;
        memcpy(active_pose,
            control->queue[control->queue_head].destination_millidegrees,
            control->joint_count * sizeof(int32_t));
        control->queue_head = (control->queue_head + 1u) %
            control->queue_capacity;
        control->queue_count--;
        memcpy(control->start_millidegrees, control->current_millidegrees,
            control->joint_count * sizeof(int32_t));
        memcpy(control->target_millidegrees,
            control->active_segment.destination_millidegrees,
            control->joint_count * sizeof(int32_t));
        control->segment_start_milliseconds = now_milliseconds;
        control->step_last_milliseconds = now_milliseconds;
        control->step_phase_thousandths = 0u;
        control->step_count_done = 0u;
        control->last_smooth_fraction = 0u;
        const uint32_t duration = control->active_segment.duration_milliseconds;
        control->segment_reciprocal = duration == 0u ? 0u :
            (UINT64_C(1) << 40u) / duration;
        control->segment_active = true;
        control->state = KCT_MOTION_STATE_MOVING;
    }

    if(control->segment_active && control->active_segment.check_support &&
        kct_motion_check_support(control,
            control->active_segment.required_support) != ESP_OK) {
        control->updating = false;

        return kct_motion_latch_fault(control, ESP_ERR_INVALID_STATE);
    }

    if(control->segment_active &&
        control->active_segment.discrete_step_movement) {
        // Never skip or merge a commanded step. A late update issues at
        // most one new position and leaves the remaining steps pending.
        // This avoids a burst of motor commands after a scheduling delay.
        uint32_t speed = control->step_rate_steps_per_second;
        size_t joint = control->active_segment.step_joint_index;
        if(!kct_motion_step_rate_valid(control, joint, speed)) {
            control->updating = false;

            return kct_motion_latch_fault(control, ESP_ERR_INVALID_STATE);
        }

        // Preserve the fractional millisecond remainder across updates.
        // If the owning task is late, issue at most one demand: motor
        // safety takes precedence over catching up through a burst.
        uint32_t elapsed_milliseconds = now_milliseconds - control->step_last_milliseconds;
        uint64_t credit = (uint64_t)control->step_phase_thousandths +
            (uint64_t)elapsed_milliseconds * speed;
        control->step_last_milliseconds = now_milliseconds;
        if(credit >= 1000u) {
            int32_t direction = control->active_segment.signed_steps > 0 ?
                1 : -1;
            int64_t proposed = (int64_t)control->current_millidegrees
                [joint] + (int64_t)direction *
                KCT_MOTION_STEP_MILLIDEGREES;
            if(proposed < control->joints[joint].minimum_millidegrees ||
                proposed > control->joints[joint].maximum_millidegrees) {
                control->updating = false;

                return kct_motion_latch_fault(control,
                    ESP_ERR_INVALID_STATE);
            }
            esp_err_t result = control->write_joint(joint,
                (int32_t)proposed);
            if(result != ESP_OK) {
                control->updating = false;

                return kct_motion_latch_fault(control, result);
            }
            control->current_millidegrees[joint] = (int32_t)proposed;
            control->step_phase_thousandths = credit >= 2000u ?
                999u : (uint32_t)(credit - 1000u);
            control->step_count_done++;
            uint32_t total = control->active_segment.signed_steps > 0 ?
                (uint32_t)control->active_segment.signed_steps :
                (uint32_t)(-control->active_segment.signed_steps);
            if(control->step_count_done == total) {
                control->segment_active = false;
                if(control->queue_count == 0u) {
                    control->state = KCT_MOTION_STATE_READY;
                }
            }
        } else {
            control->step_phase_thousandths = (uint32_t)credit;
        }
    } else if(control->segment_active) {
        uint32_t elapsed = now_milliseconds - control->segment_start_milliseconds;
        uint32_t duration = control->active_segment.duration_milliseconds;
        uint32_t fraction = kct_motion_smooth_fraction(elapsed, duration,
            control->segment_reciprocal);
        // Truncating polynomial terms can introduce a one-unit dip near
        // the ends. Keep the fraction monotonic across update calls.
        if(fraction < control->last_smooth_fraction) {
            fraction = control->last_smooth_fraction;
        }
        control->last_smooth_fraction = fraction;
        bool finished = elapsed >= duration;

        // Interpolate every joint directly in signed millidegrees.
        for(size_t index = 0; index < control->joint_count; index++) {
            const int32_t start = control->start_millidegrees[index];
            const int32_t target = control->target_millidegrees[index];
            int32_t proposed = start == target ? start :
                kct_motion_interpolate(start, target, fraction);
            if(proposed < control->joints[index].minimum_millidegrees ||
                proposed > control->joints[index].maximum_millidegrees) {
                control->updating = false;

                return kct_motion_latch_fault(control, ESP_ERR_INVALID_STATE);
            }
            if(proposed != control->current_millidegrees[index] ||
                finished) {
                esp_err_t result = control->write_joint(index, proposed);
                if(result != ESP_OK) {
                    control->updating = false;
                    return kct_motion_latch_fault(control, result);
                }
            }
            // Record the position only after a successful driver write.
            control->current_millidegrees[index] = proposed;
        }
        // The interpolated final value equals the exact integer target.
        if(finished) {
            control->segment_active = false;
            if(control->queue_count == 0) {
                control->state = KCT_MOTION_STATE_READY;
            }
        }
    }

    // Feedback is checked after commands so a stalled or runaway
    // joint causes a latched stop request on this update.
    if(kct_motion_check_feedback(control) != ESP_OK) {
        control->updating = false;

        return kct_motion_latch_fault(control, ESP_ERR_INVALID_STATE);
    }

    control->updating = false;

    return ESP_OK;
}

kct_motion_state kct_motion_control_get_state(
    const kct_motion_control *control)
{
    return control == NULL ? KCT_MOTION_STATE_UNINITIALISED :
        control->state;
}

esp_err_t kct_motion_control_get_pose(const kct_motion_control *control,
    int32_t *position_millidegrees, size_t count)
{
    if(control == NULL || position_millidegrees == NULL ||
        control->state == KCT_MOTION_STATE_UNINITIALISED ||
        count != control->joint_count) {
        return ESP_ERR_INVALID_ARG;
    }

    memcpy(position_millidegrees, control->current_millidegrees,
        count * sizeof(int32_t));

    return ESP_OK;
}

esp_err_t kct_motion_control_deinitialize(kct_motion_control *control)
{
    if(control == NULL ||
        control->state == KCT_MOTION_STATE_UNINITIALISED) {
        return ESP_ERR_INVALID_STATE;
    }

    esp_err_t result = control->disable_drives();
    if(result != ESP_OK) {
        return kct_motion_latch_fault(control, result);
    }

    // Clear internal state only after the driver has disabled power.
    // Free precisely the one allocation made at initialisation; no queue
    // slot, sensor or callback owns its own memory.
    free(control->storage);
    *control = (kct_motion_control){0};

    return ESP_OK;
}

// End of file.
