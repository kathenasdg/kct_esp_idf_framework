///
/// @file test_motion_control.c
///
/// @brief Check fixed-memory body motion, safety and two-link geometry.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

// Exercise the motion planner against fake joint, support and clock callbacks.
// Validate boundaries and fault handling without servo hardware.
// The motion planner is exercised with deterministic joint, actuator and
// clock doubles. Tests inspect queue ordering, fixed-point boundaries, safety
// limits and support-loss behaviour rather than physical motor movement.

#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "kct_motion_control.h"

// Model a driver and sensors without motors or hardware pins.
// Flags let each test deliberately introduce an unsafe condition.
static bool power_enabled;
static bool fail_disable;
// Motor writes are refused if any safety precondition fails.
static bool fail_write;
static int32_t actual_millidegrees[5];
static kct_motion_support support_state;
static size_t write_count;
static size_t disable_count;

/// @details Count actuator power-on requests for each commanded movement.
static esp_err_t test_enable(void)
{
    power_enabled = true;
    return ESP_OK;
}

/// @details Record actuator power-off operations and optionally fail to test
/// cleanup.
static esp_err_t test_disable(void)
{
    disable_count++;
    if(fail_disable) {
        return ESP_FAIL;
    }
    power_enabled = false;
    return ESP_OK;
}

/// @details Capture commanded joint position and inject motor write errors.
static esp_err_t test_write(size_t joint, int32_t angle)
{
    if(!power_enabled || fail_write || joint >= 5u) {
        return ESP_FAIL;
    }
    write_count++;
    actual_millidegrees[joint] = angle;
    return ESP_OK;
}

/// @details Return the current simulated actuator position for planning
/// feedback.
static esp_err_t test_read(size_t joint, int32_t *angle)
{
    if(joint >= 5u || angle == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    *angle = actual_millidegrees[joint];
    return ESP_OK;
}

/// @details Report whether the supporting foot remains planted during a leg
/// transfer.
static esp_err_t test_support(kct_motion_support *support)
{
    *support = support_state;
    return ESP_OK;
}

/// @details Prepare the joint fixture with its named position and motion
/// bounds.
static kct_motion_joint_configuration test_joint(const char *name,
    kct_motion_part part, kct_motion_side side)
{
    kct_motion_joint_configuration joint = {
        .part = part,
        .side = side,
        .minimum_millidegrees = -179000,
        .maximum_millidegrees = 179000,
        .maximum_speed_millidegrees_per_second = 900000,
        .maximum_acceleration_millidegrees_per_second_squared = 9000000,
        .permitted_tracking_error_millidegrees = 5000
    };
    snprintf(joint.name, sizeof(joint.name), "%s", name);
    return joint;
}

/// @brief Initialise the same five-joint simulated body for each test.
/// @details Motor power starts off, and starting angles are measured.
/// @details Reset the fake actuator and clock state to make each planner test
/// reproducible.
static void prepare(kct_motion_control *control)
{
    memset(actual_millidegrees, 0, sizeof(actual_millidegrees));
    kct_motion_joint_configuration joints[5] = {
        test_joint("left hip", KCT_MOTION_PART_HIP, KCT_MOTION_SIDE_LEFT),
        test_joint("left knee", KCT_MOTION_PART_LEG, KCT_MOTION_SIDE_LEFT),
        test_joint("right hip", KCT_MOTION_PART_HIP, KCT_MOTION_SIDE_RIGHT),
        test_joint("right knee", KCT_MOTION_PART_LEG, KCT_MOTION_SIDE_RIGHT),
        test_joint("hand", KCT_MOTION_PART_HAND, KCT_MOTION_SIDE_LEFT)
    };
    // A knee remains a LEG for grouped movement and biped planning,
    // even though its optional anatomical identity is more precise.
    joints[0].location = KCT_MOTION_JOINT_HIP;
    joints[1].location = KCT_MOTION_JOINT_KNEE;
    joints[2].location = KCT_MOTION_JOINT_HIP;
    joints[3].location = KCT_MOTION_JOINT_KNEE;
    joints[4].location = KCT_MOTION_JOINT_FINGER;
    assert(kct_motion_control_initialize(control, joints, 5,
        test_write, test_enable, test_disable) == ESP_OK);
    assert(!power_enabled);
    assert(kct_motion_control_set_feedback(control, test_read,
        test_support) == ESP_OK);
    int32_t pose[5] = {0};
    assert(kct_motion_control_set_current_pose(control, pose, 5) == ESP_OK);
    assert(kct_motion_control_arm(control) == ESP_OK);
    assert(power_enabled);
}

/// @brief Confirm anatomical identities and body-region grouping.
/// @details Precise locations must survive configuration copying without
/// changing region-wide selection, joint order or biped grouping.
static void test_joint_identity_and_grouping(void)
{
    kct_motion_control control = {0};
    prepare(&control);

    // Check the public configuration is copied with the identity intact.
    assert(control.joints[0].location == KCT_MOTION_JOINT_HIP);
    assert(control.joints[1].location == KCT_MOTION_JOINT_KNEE);
    assert(control.joints[2].location == KCT_MOTION_JOINT_HIP);
    assert(control.joints[3].location == KCT_MOTION_JOINT_KNEE);
    assert(control.joints[4].location == KCT_MOTION_JOINT_FINGER);
    assert(control.joints[1].part == KCT_MOTION_PART_LEG);
    assert(strcmp(control.joints[1].name, "left knee") == 0);

    // A left-leg request still selects only its knee in this fixture.
    // The precise KNEE identity does not change the regional selector.
    int32_t knee_target[1] = {10000};
    assert(kct_motion_control_move_part(&control, KCT_MOTION_PART_LEG,
        KCT_MOTION_SIDE_LEFT, knee_target, 1, 1000) == ESP_OK);
    assert(control.queue_count == 1u);
    assert(control.queue[0].destination_millidegrees[1] == 10000);
    assert(control.queue[0].destination_millidegrees[3] == 0);

    // BODY and BOTH together remain the all-joints wildcard.
    int32_t body_target[5] = {1000, 2000, 3000, 4000, 5000};
    assert(kct_motion_control_move_part(&control, KCT_MOTION_PART_BODY,
        KCT_MOTION_SIDE_BOTH, body_target, 5, 1000) == ESP_OK);
    assert(control.queue_count == 2u);
    for(size_t index = 0; index < 5; index++) {
        assert(control.queue[1].destination_millidegrees[index] ==
            body_target[index]);
    }

    // Invalid negative region and side values must not change the queue.
    assert(kct_motion_control_move_part(&control, (kct_motion_part)-1,
        KCT_MOTION_SIDE_LEFT, knee_target, 1, 1000) ==
        ESP_ERR_INVALID_ARG);
    assert(kct_motion_control_move_part(&control, KCT_MOTION_PART_LEG,
        (kct_motion_side)-1, knee_target, 1, 1000) ==
        ESP_ERR_INVALID_ARG);
    assert(control.queue_count == 2u);
    assert(kct_motion_control_deinitialize(&control) == ESP_OK);
}

/// @brief Reject invalid identity data before changing the drive state.
/// @details An omitted optional location has the zero UNSPECIFIED value.
/// Invalid identity values must be rejected without touching the driver.
static void test_joint_identity_validation(void)
{
    kct_motion_joint_configuration joint = test_joint("wrist",
        KCT_MOTION_PART_WRIST, KCT_MOTION_SIDE_LEFT);
    kct_motion_control control = {0};
    size_t old_disables = disable_count;

    // Designated initialisers leave omitted optional fields at zero.
    assert(joint.location == KCT_MOTION_JOINT_UNSPECIFIED);
    assert(kct_motion_control_initialize(&control, &joint, 1,
        test_write, test_enable, test_disable) == ESP_OK);
    assert(control.joints[0].location == KCT_MOTION_JOINT_UNSPECIFIED);
    assert(kct_motion_control_deinitialize(&control) == ESP_OK);
    old_disables = disable_count;

    // A failed initialisation must not call the motor driver or commit
    // any part of the invalid joint configuration to controller state.
    kct_motion_joint_configuration invalid = joint;
    invalid.part = (kct_motion_part)-1;
    assert(kct_motion_control_initialize(&control, &invalid, 1,
        test_write, test_enable, test_disable) == ESP_ERR_INVALID_ARG);
    invalid = joint;
    invalid.part = (kct_motion_part)(KCT_MOTION_PART_BODY + 1);
    assert(kct_motion_control_initialize(&control, &invalid, 1,
        test_write, test_enable, test_disable) == ESP_ERR_INVALID_ARG);
    invalid = joint;
    invalid.side = (kct_motion_side)-1;
    assert(kct_motion_control_initialize(&control, &invalid, 1,
        test_write, test_enable, test_disable) == ESP_ERR_INVALID_ARG);
    invalid = joint;
    invalid.side = (kct_motion_side)(KCT_MOTION_SIDE_BOTH + 1);
    assert(kct_motion_control_initialize(&control, &invalid, 1,
        test_write, test_enable, test_disable) == ESP_ERR_INVALID_ARG);
    invalid = joint;
    invalid.location = (kct_motion_joint_location)-1;
    assert(kct_motion_control_initialize(&control, &invalid, 1,
        test_write, test_enable, test_disable) == ESP_ERR_INVALID_ARG);
    invalid = joint;
    invalid.location = (kct_motion_joint_location)(KCT_MOTION_JOINT_TOE + 1);
    assert(kct_motion_control_initialize(&control, &invalid, 1,
        test_write, test_enable, test_disable) == ESP_ERR_INVALID_ARG);
    assert(control.state == KCT_MOTION_STATE_UNINITIALISED);
    assert(disable_count == old_disables);
}

/// @brief Check timeouts, smooth midpoints and rejected joint limits.
/// @details Inspect intermediate motion positions and reject targets outside
/// joint limits.
static void test_smooth_moves(void)
{
    // Check interpolated movement requests against the
    // expected joint callback count and target positions.
    kct_motion_control control = {0};
    prepare(&control);
    assert(kct_motion_control_move_joint(&control, 4, 20000, 1000) ==
        ESP_OK);
    assert(kct_motion_control_update(&control, 0) == ESP_OK);
    // Missing feedback should fault the movement and turn off motor power.
    assert(kct_motion_control_update(&control, 250) == ESP_ERR_TIMEOUT);
    assert(kct_motion_control_get_state(&control) ==
        KCT_MOTION_STATE_FAULT);
    assert(!power_enabled);
    assert(kct_motion_control_clear_fault(&control) == ESP_OK);
    assert(kct_motion_control_arm(&control) == ESP_ERR_INVALID_STATE);
    int32_t pose[5] = {0};
    assert(kct_motion_control_set_current_pose(&control, pose, 5) == ESP_OK);
    assert(kct_motion_control_arm(&control) == ESP_OK);
    assert(kct_motion_control_move_joint(&control, 4, 20000, 1000) ==
        ESP_OK);
    // Include the trajectory midpoint and final target in the sample set.
    for(uint32_t ms = 0; ms <= 1000; ms += 20) {
        assert(kct_motion_control_update(&control, ms) == ESP_OK);
        if(ms == 500) {
            assert(llabs(actual_millidegrees[4] - 10000) < 10);
        }
    }
    assert(kct_motion_control_get_state(&control) ==
        KCT_MOTION_STATE_READY);
    assert(llabs(actual_millidegrees[4] - 20000) < 1);
    assert(write_count > 0);
    assert(kct_motion_control_move_joint(&control, 4, 200000, 1000) ==
        ESP_ERR_INVALID_ARG);
    assert(kct_motion_control_move_joint(&control, 4, 100000, 20) ==
        ESP_ERR_INVALID_ARG);

    int32_t left[2] = {15000, 30000};
    assert(kct_motion_control_move_part(&control, KCT_MOTION_PART_HIP,
        KCT_MOTION_SIDE_LEFT, left, 2, 1000) == ESP_ERR_INVALID_ARG);
    assert(kct_motion_control_move_part(&control, KCT_MOTION_PART_HIP,
        KCT_MOTION_SIDE_LEFT, left, 1, 1000) == ESP_OK);
    assert(control.queue_count == 1u);
    assert(kct_motion_control_disarm(&control) == ESP_OK);
    assert(control.queue_count == 0);
    assert(!power_enabled);
    assert(kct_motion_control_deinitialize(&control) == ESP_OK);
}

/// @brief Exercise full queues, write failures and failed drive disable.
/// @details A full queue or actuator failure must not silently lose the current
/// motion state.
static void test_queue_and_faults(void)
{
    // A faulted planner must reject further queued work
    // and recover only through its documented reset path.
    kct_motion_control control = {0};
    prepare(&control);
    for(size_t index = 0; index < control.queue_capacity; index++) {
        int32_t position = index % 2u == 0 ? 5000 : 0;
        assert(kct_motion_control_move_joint(&control, 4,
            position, 200) == ESP_OK);
    }
    assert(kct_motion_control_move_joint(&control, 4,
        10000, 200) == ESP_ERR_NO_MEM);
    assert(kct_motion_control_emergency_stop(&control) == ESP_OK);
    assert(control.queue_count == 0);
    assert(!power_enabled);
    assert(kct_motion_control_clear_fault(&control) == ESP_OK);
    int32_t pose[5] = {0};
    assert(kct_motion_control_set_current_pose(&control, pose, 5) == ESP_OK);
    assert(kct_motion_control_arm(&control) == ESP_OK);
    // The simulated actuator can fail after a movement was accepted.
    fail_write = true;
    assert(kct_motion_control_move_joint(&control, 4, 10000,
        1000) == ESP_OK);
    assert(kct_motion_control_update(&control, 0) == ESP_OK);
    assert(kct_motion_control_update(&control, 20) == ESP_FAIL);
    assert(control.state == KCT_MOTION_STATE_FAULT);
    assert(!power_enabled);
    fail_write = false;
    assert(kct_motion_control_clear_fault(&control) == ESP_OK);
    // A failed disable callback still needs an observable fault result.
    fail_disable = true;
    assert(kct_motion_control_deinitialize(&control) == ESP_FAIL);
    assert(control.state == KCT_MOTION_STATE_FAULT);
    fail_disable = false;
    assert(kct_motion_control_deinitialize(&control) == ESP_OK);
}

/// @brief Rebuild a solved foot position from the resulting angles.
/// @details Validate solved angles by calculating the expected foot position
/// again.
static void test_inverse_kinematics(void)
{
    kct_motion_two_link leg = {
        .root_joint_index = 0,
        .bend_joint_index = 1,
        .first_length_millimetres = 100,
        .second_length_millimetres = 100,
        .positive_bend = true
    };
    int32_t hip = 0;
    int32_t knee = 0;
    assert(kct_motion_control_solve_two_link(&leg, 0, 170,
        &hip, &knee) == ESP_OK);
    // The exact solution is approximately -31.788 and +63.577 degrees.
    // Integer CORDIC may differ by a few millidegrees from that value.
    assert(llabs((int64_t)hip + 31788) <= 20);
    assert(llabs((int64_t)knee - 63577) <= 20);
    assert(kct_motion_control_solve_two_link(&leg, 0, 250,
        &hip, &knee) == ESP_ERR_INVALID_ARG);
    assert(kct_motion_control_solve_two_link(&leg, 0, 200,
        &hip, &knee) == ESP_ERR_INVALID_ARG);
    leg.positive_bend = false;
    assert(kct_motion_control_solve_two_link(&leg, 0, 170,
        &hip, &knee) == ESP_OK);
    assert(knee < 0);
    assert(llabs((int64_t)hip - 31788) <= 20);
    assert(llabs((int64_t)knee + 63577) <= 20);
}

/// @brief Test integer geometry close to a folded joint in all quadrants.
/// @details Small target vectors must retain enough CORDIC precision to
/// produce stable millidegree angles without floating-point arithmetic.
static void test_integer_kinematics_boundaries(void)
{
    kct_motion_two_link leg = {0, 1, 184, 189, true};
    int32_t root = 0;
    int32_t bend = 0;
    assert(kct_motion_control_solve_two_link(&leg, 9, -2,
        &root, &bend) == ESP_OK);
    assert(llabs((int64_t)root + 19115) <= 25);
    assert(llabs((int64_t)bend - 177620) <= 25);

    leg.first_length_millimetres = 257;
    leg.second_length_millimetres = 288;
    assert(kct_motion_control_solve_two_link(&leg, -23, -24,
        &root, &bend) == ESP_OK);
    assert(llabs((int64_t)root - 66242) <= 25);
    assert(llabs((int64_t)bend - 177473) <= 25);

    // Reject invalid link dimensions and extreme coordinates before
    // any squared products or trigonometric operations are performed.
    assert(kct_motion_control_solve_two_link(&leg, INT32_MAX,
        INT32_MAX, &root, &bend) == ESP_ERR_INVALID_ARG);
    leg.first_length_millimetres = INT32_MAX;
    assert(kct_motion_control_solve_two_link(&leg, 0, 170,
        &root, &bend) == ESP_ERR_INVALID_ARG);
    leg.first_length_millimetres = 100;
    leg.second_length_millimetres = 100;
    assert(kct_motion_control_solve_two_link(&leg, 0, -170,
        &root, &bend) == ESP_OK);
    assert(llabs((int64_t)root - 148212) <= 25);
}

/// @brief Integer joint ranges cannot wrap or truncate during validation.
static void test_integer_position_boundaries(void)
{
    kct_motion_control control = {0};
    kct_motion_joint_configuration joint = test_joint("wide",
        KCT_MOTION_PART_WRIST, KCT_MOTION_SIDE_LEFT);
    joint.minimum_millidegrees = -1000000000;
    joint.maximum_millidegrees = 1000000000;
    joint.maximum_speed_millidegrees_per_second = 1000000000;
    joint.maximum_acceleration_millidegrees_per_second_squared = 1000000000;
    assert(kct_motion_control_initialize(&control, &joint, 1u,
        test_write, test_enable, test_disable) == ESP_OK);
    int32_t invalid[1] = {INT32_MAX};
    assert(kct_motion_control_set_current_pose(&control, invalid,
        1u) == ESP_ERR_INVALID_ARG);
    int32_t origin[1] = {1000000000};
    assert(kct_motion_control_set_current_pose(&control, origin,
        1u) == ESP_OK);
    assert(kct_motion_control_arm(&control) == ESP_OK);
    assert(kct_motion_control_move_joint_steps(&control, 0u, 1) ==
        ESP_ERR_INVALID_ARG);
    assert(kct_motion_control_move_joint(&control, 0u, INT32_MIN,
        1000u) == ESP_ERR_INVALID_ARG);
    assert(kct_motion_control_move_joint_steps(&control, 0u, -1) ==
        ESP_OK);
    assert(control.queue[0].destination_millidegrees[0] == 999998200);
    assert(kct_motion_control_update(&control, 0u) == ESP_OK);
    for(uint32_t ms = 20u; ms < 500u; ms += 20u) {
        assert(kct_motion_control_update(&control, ms) == ESP_OK);
    }
    assert(kct_motion_control_update(&control, 500u) == ESP_OK);
    assert(actual_millidegrees[0] == 999998200);
    assert(kct_motion_control_deinitialize(&control) == ESP_OK);
}

/// @brief Stop a two-stage leg swing when the standing foot loses contact.
/// @details Loss of support must interrupt a commanded swing before unstable
/// motion.
static void test_biped_support(void)
{
    // Balance and support changes must honour the declared
    // number of joints and their configured limits.
    kct_motion_control control = {0};
    prepare(&control);
    kct_motion_biped biped = {
        .left_leg = {0, 1, 100, 100, true},
        .right_leg = {2, 3, 100, 100, true},
        .standing_foot_distance_millimetres = 170
    };
    support_state = KCT_MOTION_SUPPORT_NONE;
    assert(kct_motion_control_plan_biped_step(&control, &biped,
        KCT_MOTION_SIDE_LEFT, 20, 20, 2000) ==
        ESP_ERR_INVALID_STATE);
    assert(control.queue_count == 0);
    support_state = KCT_MOTION_SUPPORT_RIGHT;
    assert(kct_motion_control_plan_biped_step(&control, &biped,
        KCT_MOTION_SIDE_LEFT, 20, 20, 2000) == ESP_OK);
    assert(control.queue_count == 2);
    assert(kct_motion_control_update(&control, 0) == ESP_OK);
    for(uint32_t ms = 20; ms <= 400; ms += 20) {
        assert(kct_motion_control_update(&control, ms) == ESP_OK);
    }
    support_state = KCT_MOTION_SUPPORT_NONE;
    assert(kct_motion_control_update(&control, 420) ==
        ESP_ERR_INVALID_STATE);
    assert(control.state == KCT_MOTION_STATE_FAULT);
    assert(control.queue_count == 0);
    assert(!power_enabled);
    assert(kct_motion_control_clear_fault(&control) == ESP_OK);
    assert(kct_motion_control_deinitialize(&control) == ESP_OK);
}

/// @brief Exercise negative travel, smooth curves and clock wraparound.
/// @details The integer interpolation must work in either direction and
/// continue to use the correct elapsed time across a 32-bit clock wrap.
// Clock wrap and signed arithmetic are common embedded boundary cases.
/// @details Exercise signed limits and wraparound clock arithmetic without real
/// elapsed time.
static void test_signed_fixed_point_and_clock_wrap(void)
{
    // Fixed-point negative positions and a wrapping clock
    // must not cause an incorrect move or time interval.
    kct_motion_control control = {0};
    prepare(&control);
    assert(kct_motion_control_move_joint(&control, 4, -20000,
        1000) == ESP_OK);

    // Wrap the clock during a movement to check unsigned elapsed time.
    uint32_t start = UINT32_MAX - 499u;
    int32_t previous = 0;
    for(uint32_t elapsed = 0; elapsed <= 1000; elapsed += 20) {
        assert(kct_motion_control_update(&control, start + elapsed) ==
            ESP_OK);
        // Every intermediate value must stay inside the joint limits.
        assert(actual_millidegrees[4] <= previous);
        assert(actual_millidegrees[4] >= -20000);
        if(elapsed == 500u) {
            assert(llabs(actual_millidegrees[4] + 10000) < 2);
        }
        previous = actual_millidegrees[4];
    }
    assert(llabs(actual_millidegrees[4] + 20000) == 0);
    assert(control.state == KCT_MOTION_STATE_READY);
    assert(kct_motion_control_deinitialize(&control) == ESP_OK);
}

/// @brief Ensure a long integer movement finishes at the exact target.
/// @details A 60-second update exercises wide integer products and
/// preserves millidegree precision without intermediate rounding to float.
static void test_long_duration_and_integer_target(void)
{
    // Long updates and precise integer targets must remain accurate
    // without losing millidegrees in the interpolation calculation.
    kct_motion_control control = {0};
    prepare(&control);
    assert(kct_motion_control_move_joint(&control, 4, 123457,
        60000) == ESP_OK);
    int32_t previous = 0;
    for(uint32_t elapsed = 0; elapsed <= 60000; elapsed += 100) {
        assert(kct_motion_control_update(&control, elapsed) == ESP_OK);
        assert(actual_millidegrees[4] >= previous);
        assert(actual_millidegrees[4] <= 123457);
        if(elapsed == 30000u) {
            assert(llabs(actual_millidegrees[4] - 61728) < 2);
        }
        previous = actual_millidegrees[4];
    }
    assert(actual_millidegrees[4] == 123457);
    assert(control.state == KCT_MOTION_STATE_READY);
    assert(kct_motion_control_deinitialize(&control) == ESP_OK);
}

/// @brief Reject invalid integer bounds and unsafe movement rates.
/// @details Reject unreachable positions before entering the actuator
/// callbacks.
static void test_precision_and_rate_limits(void)
{
    // Requested speed and precision limits must apply
    // before the actuator callback is invoked.
    kct_motion_control control = {0};
    kct_motion_joint_configuration joint = test_joint("fine wrist",
        KCT_MOTION_PART_WRIST, KCT_MOTION_SIDE_LEFT);
    // Equal integer limits cannot represent any permitted movement.
    joint.minimum_millidegrees = 0;
    joint.maximum_millidegrees = 0;
    assert(kct_motion_control_initialize(&control, &joint, 1,
        test_write, test_enable, test_disable) == ESP_ERR_INVALID_ARG);
    assert(control.state == KCT_MOTION_STATE_UNINITIALISED);

    joint.minimum_millidegrees = -10000;
    joint.maximum_millidegrees = 10000;
    assert(kct_motion_control_initialize(&control, &joint, 1,
        test_write, test_enable, test_disable) == ESP_OK);
    int32_t origin[1] = {0};
    assert(kct_motion_control_set_current_pose(&control, origin, 1) ==
        ESP_OK);
    assert(kct_motion_control_arm(&control) == ESP_OK);
    assert(kct_motion_control_move_joint(&control, 0, 10000,
        1000) == ESP_OK);
    assert(kct_motion_control_move_joint(&control, 0, 10001,
        1000) == ESP_ERR_INVALID_ARG);
    assert(kct_motion_control_disarm(&control) == ESP_OK);
    assert(kct_motion_control_deinitialize(&control) == ESP_OK);

    // The rate check rounds the quintic acceleration factor upwards.
    // It may reject a borderline limit but must not silently exceed it.
    control = (kct_motion_control){0};
    joint.minimum_millidegrees = -179000;
    joint.maximum_millidegrees = 179000;
    joint.maximum_speed_millidegrees_per_second = 100000;
    joint.maximum_acceleration_millidegrees_per_second_squared = 5770;
    assert(kct_motion_control_initialize(&control, &joint, 1,
        test_write, test_enable, test_disable) == ESP_OK);
    assert(kct_motion_control_set_current_pose(&control, origin, 1) ==
        ESP_OK);
    assert(kct_motion_control_arm(&control) == ESP_OK);
    assert(kct_motion_control_move_joint(&control, 0, 1000, 1000) ==
        ESP_ERR_INVALID_ARG);
    control.joints[0].maximum_acceleration_millidegrees_per_second_squared =
        5800;
    assert(kct_motion_control_move_joint(&control, 0, 1000, 1000) ==
        ESP_OK);
    assert(kct_motion_control_disarm(&control) == ESP_OK);
    assert(kct_motion_control_deinitialize(&control) == ESP_OK);
}

/// @brief Exercise both example wrist legs and restart controller ownership.
/// @details The second target must remain queued throughout the first leg.
/// Deinitialising and reinitialising simulates a green RESTART press.
static void test_two_leg_wrist_restart(void)
{
    kct_motion_control control = {0};
    prepare(&control);
    assert(kct_motion_control_move_joint(&control, 4u, 30000,
        30000u) == ESP_OK);
    assert(kct_motion_control_move_joint(&control, 4u, -15000,
        30000u) == ESP_OK);
    assert(control.queue_count == 2u);

    for(uint32_t elapsed = 0u; elapsed <= 60020u; elapsed += 20u) {
        assert(kct_motion_control_update(&control, elapsed) == ESP_OK);
        if(elapsed == 30000u) {
            assert(actual_millidegrees[4] == 30000);
            assert(control.state == KCT_MOTION_STATE_MOVING);
        }
        if(elapsed == 45020u) {
            assert(llabs(actual_millidegrees[4] - 7500) < 2);
        }
    }
    assert(control.state == KCT_MOTION_STATE_READY);
    assert(control.queue_count == 0u);
    assert(actual_millidegrees[4] == -15000);
    assert(kct_motion_control_deinitialize(&control) == ESP_OK);

    // The old worker has ended: the next run starts at zero rather
    // than continuing from the completed -15 degree position.
    prepare(&control);
    assert(actual_millidegrees[4] == 0);
    assert(kct_motion_control_move_joint(&control, 4u, 30000,
        30000u) == ESP_OK);
    assert(kct_motion_control_move_joint(&control, 4u, -15000,
        30000u) == ESP_OK);
    assert(kct_motion_control_update(&control, 70000u) == ESP_OK);
    assert(actual_millidegrees[4] == 0);
    assert(control.state == KCT_MOTION_STATE_MOVING);
    for(uint32_t elapsed = 70020u; elapsed <= 75000u;
        elapsed += 20u) {
        assert(kct_motion_control_update(&control, elapsed) == ESP_OK);
    }
    assert(actual_millidegrees[4] > 0);
    // A restart during motion must discard both pending trajectories.
    assert(kct_motion_control_deinitialize(&control) == ESP_OK);
    prepare(&control);
    assert(actual_millidegrees[4] == 0);
    assert(control.queue_count == 0u);
    assert(control.state == KCT_MOTION_STATE_READY);
    assert(kct_motion_control_deinitialize(&control) == ESP_OK);
}

/// @brief Verify the example's two independent wrist axes in four legs.
/// @details The first two moves affect the sideways (top) joint only;
/// the final two affect the vertical (side) joint only. The queued pose
/// should hold the completed axis while the other one moves.
static void test_four_leg_two_axis_wrist(void)
{
    kct_motion_control control = {0};
    kct_motion_joint_configuration joints[2] = {
        test_joint("sideways", KCT_MOTION_PART_WRIST,
            KCT_MOTION_SIDE_LEFT),
        test_joint("up down", KCT_MOTION_PART_WRIST,
            KCT_MOTION_SIDE_LEFT)
    };
    joints[0].location = KCT_MOTION_JOINT_WRIST;
    joints[1].location = KCT_MOTION_JOINT_WRIST;
    memset(actual_millidegrees, 0, sizeof(actual_millidegrees));
    assert(kct_motion_control_initialize_with_queue_capacity(
        &control, joints, 2u, test_write, test_enable, test_disable,
        4u) == ESP_OK);
    const int32_t origin[2] = {0, 0};
    assert(kct_motion_control_set_current_pose(&control, origin,
        2u) == ESP_OK);
    assert(kct_motion_control_arm(&control) == ESP_OK);

    assert(kct_motion_control_move_joint(&control, 0u, 30000,
        30000u) == ESP_OK);
    assert(kct_motion_control_move_joint(&control, 0u, -30000,
        30000u) == ESP_OK);
    assert(kct_motion_control_move_joint(&control, 1u, -30000,
        30000u) == ESP_OK);
    assert(kct_motion_control_move_joint(&control, 1u, 30000,
        30000u) == ESP_OK);
    assert(control.queue_count == 4u);
    assert(control.queue[0].destination_millidegrees[0] == 30000);
    assert(control.queue[0].destination_millidegrees[1] == 0);
    assert(control.queue[1].destination_millidegrees[0] == -30000);
    assert(control.queue[1].destination_millidegrees[1] == 0);
    assert(control.queue[2].destination_millidegrees[0] == -30000);
    assert(control.queue[2].destination_millidegrees[1] == -30000);
    assert(control.queue[3].destination_millidegrees[0] == -30000);
    assert(control.queue[3].destination_millidegrees[1] == 30000);

    // Each new segment begins on the tick after the preceding one ends.
    // Check both coordinates at the end of every 30-second stage.
    for(uint32_t elapsed = 0u; elapsed <= 120060u; elapsed += 20u) {
        assert(kct_motion_control_update(&control, elapsed) == ESP_OK);
        if(elapsed == 30000u) {
            assert(actual_millidegrees[0] == 30000);
            assert(actual_millidegrees[1] == 0);
        } else if(elapsed == 60020u) {
            assert(actual_millidegrees[0] == -30000);
            assert(actual_millidegrees[1] == 0);
        } else if(elapsed == 90040u) {
            assert(actual_millidegrees[0] == -30000);
            assert(actual_millidegrees[1] == -30000);
        }
    }
    assert(control.state == KCT_MOTION_STATE_READY);
    assert(control.queue_count == 0u);
    assert(actual_millidegrees[0] == -30000);
    assert(actual_millidegrees[1] == 30000);
    assert(kct_motion_control_deinitialize(&control) == ESP_OK);
}

/// @brief Confirm exact 1.8-degree demands and live speed control.
/// @details Exercises forwards and reverse steps, rate changes and a
/// driver write failure without relying on actual stepper hardware.
static void test_discrete_steps(void)
{
    kct_motion_control control = {0};
    prepare(&control);
    assert(control.step_rate_steps_per_second == 2u);
    assert(kct_motion_control_set_step_speed(&control, 0u) ==
        ESP_ERR_INVALID_ARG);
    assert(kct_motion_control_set_step_speed(&control, 21u) ==
        ESP_ERR_INVALID_ARG);
    assert(kct_motion_control_move_joint_steps(&control, 4u, 0) ==
        ESP_ERR_INVALID_ARG);
    assert(kct_motion_control_move_joint_steps(&control, 4u, 10001) ==
        ESP_ERR_INVALID_ARG);
    assert(kct_motion_control_move_joint_steps(&control, 4u, 100) ==
        ESP_ERR_INVALID_ARG);
    assert(kct_motion_control_move_joint_steps(&control, 4u, 3) ==
        ESP_OK);
    assert(control.queue[0].discrete_step_movement);
    assert(llabs(control.queue[0].destination_millidegrees[4] - 5400) == 0);
    assert(kct_motion_control_update(&control, 0u) == ESP_OK);
    size_t writes = write_count;
    assert(kct_motion_control_update(&control, 480u) ==
        ESP_ERR_TIMEOUT);
    assert(control.state == KCT_MOTION_STATE_FAULT);
    assert(write_count == writes);
    assert(kct_motion_control_deinitialize(&control) == ESP_OK);

    prepare(&control);
    assert(kct_motion_control_move_joint_steps(&control, 4u, 3) ==
        ESP_OK);
    assert(kct_motion_control_update(&control, 0u) == ESP_OK);
    for(uint32_t time = 20u; time < 500u; time += 20u) {
        assert(kct_motion_control_update(&control, time) == ESP_OK);
    }
    assert(actual_millidegrees[4] == 0);
    assert(kct_motion_control_update(&control, 500u) == ESP_OK);
    assert(llabs(actual_millidegrees[4] - 1800) == 0);
    assert(kct_motion_control_set_step_speed(&control, 5u) == ESP_OK);
    for(uint32_t time = 520u; time < 700u; time += 20u) {
        assert(kct_motion_control_update(&control, time) == ESP_OK);
    }
    assert(llabs(actual_millidegrees[4] - 1800) == 0);
    assert(kct_motion_control_update(&control, 700u) == ESP_OK);
    assert(llabs(actual_millidegrees[4] - 3600) == 0);
    for(uint32_t time = 720u; time < 900u; time += 20u) {
        assert(kct_motion_control_update(&control, time) == ESP_OK);
    }
    assert(kct_motion_control_update(&control, 900u) == ESP_OK);
    assert(llabs(actual_millidegrees[4] - 5400) == 0);
    assert(control.state == KCT_MOTION_STATE_READY);
    assert(kct_motion_control_move_joint_steps(&control, 4u, -3) ==
        ESP_OK);
    for(uint32_t time = 920u; time <= 1540u; time += 20u) {
        assert(kct_motion_control_update(&control, time) == ESP_OK);
    }
    assert(llabs(actual_millidegrees[4]) == 0);
    assert(control.state == KCT_MOTION_STATE_READY);
    assert(kct_motion_control_deinitialize(&control) == ESP_OK);

    prepare(&control);
    assert(kct_motion_control_move_joint_steps(&control, 4u, 1) ==
        ESP_OK);
    assert(kct_motion_control_update(&control, 0u) == ESP_OK);
    fail_write = true;
    for(uint32_t time = 20u; time < 500u; time += 20u) {
        assert(kct_motion_control_update(&control, time) == ESP_OK);
    }
    assert(kct_motion_control_update(&control, 500u) == ESP_FAIL);
    assert(control.state == KCT_MOTION_STATE_FAULT);
    assert(!power_enabled);
    fail_write = false;
    assert(kct_motion_control_deinitialize(&control) == ESP_OK);
}

/// @brief Run the complete four-stage wrist demonstration in full steps.
/// @details No two consecutive actuator commands may leap across an
/// intermediate 1.8-degree position or move the inactive joint.
static void test_four_stage_discrete_wrist(void)
{
    kct_motion_control control = {0};
    kct_motion_joint_configuration joints[2] = {
        test_joint("top wrist", KCT_MOTION_PART_WRIST,
            KCT_MOTION_SIDE_LEFT),
        test_joint("side wrist", KCT_MOTION_PART_WRIST,
            KCT_MOTION_SIDE_LEFT)
    };
    assert(kct_motion_control_initialize_with_queue_capacity(
        &control, joints, 2u, test_write, test_enable, test_disable,
        4u) == ESP_OK);
    int32_t pose[2] = {0, 0};
    assert(kct_motion_control_set_current_pose(&control, pose, 2u) ==
        ESP_OK);
    assert(kct_motion_control_arm(&control) == ESP_OK);
    assert(kct_motion_control_set_step_speed(&control, 10u) == ESP_OK);
    assert(kct_motion_control_move_joint_steps(&control, 0u, 17) ==
        ESP_OK);
    assert(kct_motion_control_move_joint_steps(&control, 0u, -34) ==
        ESP_OK);
    assert(kct_motion_control_move_joint_steps(&control, 1u, -17) ==
        ESP_OK);
    assert(kct_motion_control_move_joint_steps(&control, 1u, 34) ==
        ESP_OK);
    assert(llabs(control.queue[0].destination_millidegrees[0] - 30600) == 0);
    assert(llabs(control.queue[1].destination_millidegrees[0] + 30600) == 0);
    assert(llabs(control.queue[2].destination_millidegrees[1] + 30600) == 0);
    assert(llabs(control.queue[3].destination_millidegrees[1] - 30600) == 0);
    size_t before = write_count;
    int32_t previous[2] = {0, 0};
    for(uint32_t now = 0u; now < 15000u; now += 20u) {
        assert(kct_motion_control_update(&control, now) == ESP_OK);
        for(size_t joint = 0u; joint < 2u; joint++) {
            int32_t change = actual_millidegrees[joint] - previous[joint];
            assert(change == 0 || llabs((int64_t)change) == 1800);
            previous[joint] = actual_millidegrees[joint];
        }
        if(control.state == KCT_MOTION_STATE_READY) {
            break;
        }
    }
    assert(write_count - before == 102u);
    assert(control.state == KCT_MOTION_STATE_READY);
    assert(llabs(actual_millidegrees[0] + 30600) == 0);
    assert(llabs(actual_millidegrees[1] - 30600) == 0);
    assert(kct_motion_control_deinitialize(&control) == ESP_OK);
}

/// @brief Check joint-count allocation, queue reuse and fractional timing.
/// @details At 15 steps/s, 20 ms polling must finish 15 steps after one
/// second, rather than drifting to the older 12.5 steps/s schedule.
static void test_fractional_step_timing_and_compact_storage(void)
{
    kct_motion_joint_configuration joint = test_joint("step timing",
        KCT_MOTION_PART_WRIST, KCT_MOTION_SIDE_LEFT);
    joint.maximum_acceleration_millidegrees_per_second_squared = 500000;
    kct_motion_control control = {0};
    assert(sizeof(control) < 512u);
    assert(kct_motion_control_initialize(&control, &joint, 1u,
        test_write, test_enable, test_disable) == ESP_OK);
    assert(control.storage != NULL);
    assert(control.joints != NULL && control.queue != NULL);
    assert(control.active_segment.destination_millidegrees !=
        control.queue[0].destination_millidegrees);
    int32_t origin[1] = {0};
    assert(kct_motion_control_set_current_pose(&control, origin, 1u) ==
        ESP_OK);
    assert(kct_motion_control_arm(&control) == ESP_OK);
    assert(kct_motion_control_set_step_speed(&control, 15u) == ESP_OK);
    assert(kct_motion_control_move_joint_steps(&control, 0u, 15) ==
        ESP_OK);
    size_t first_write = write_count;
    for(uint32_t now = 0u; now <= 1000u; now += 20u) {
        assert(kct_motion_control_update(&control, now) == ESP_OK);
    }
    assert(write_count - first_write == 15u);
    assert(control.current_millidegrees[0] == 27000);
    assert(control.state == KCT_MOTION_STATE_READY);
    assert(kct_motion_control_deinitialize(&control) == ESP_OK);
    assert(control.storage == NULL && control.queue == NULL);

    // The ring can refill its just-dequeued slot while the active move
    // still uses the original independent destination pose.
    control = (kct_motion_control){0};
    assert(kct_motion_control_initialize_with_queue_capacity(
        &control, &joint, 1u, test_write, test_enable, test_disable,
        1u) == ESP_ERR_INVALID_ARG);
    assert(kct_motion_control_initialize_with_queue_capacity(
        &control, &joint, 1u, test_write, test_enable, test_disable,
        2u) == ESP_OK);
    assert(control.queue_capacity == 2u);
    assert(kct_motion_control_set_current_pose(&control, origin, 1u) ==
        ESP_OK);
    assert(kct_motion_control_arm(&control) == ESP_OK);
    assert(kct_motion_control_set_step_speed(&control, 10u) == ESP_OK);
    for(size_t index = 0u; index < control.queue_capacity; index++) {
        assert(kct_motion_control_move_joint_steps(&control, 0u, 1) ==
            ESP_OK);
    }
    assert(kct_motion_control_update(&control, 0u) == ESP_OK);
    assert(control.queue_count == control.queue_capacity - 1u);
    assert(kct_motion_control_move_joint_steps(&control, 0u, 1) ==
        ESP_OK);
    assert(control.active_segment.destination_millidegrees[0] == 1800);
    for(uint32_t now = 20u; now <= 100u; now += 20u) {
        assert(kct_motion_control_update(&control, now) == ESP_OK);
    }
    assert(control.current_millidegrees[0] == 1800);
    assert(kct_motion_control_deinitialize(&control) == ESP_OK);
}

// Keep this host test deterministic so failures are easy to repeat.
/// @details Run all movement and safety scenarios against the same
/// deterministic callback interface.
int main(void)
{
    support_state = KCT_MOTION_SUPPORT_BOTH;
    test_joint_identity_and_grouping();
    test_joint_identity_validation();
    test_smooth_moves();
    test_queue_and_faults();
    test_inverse_kinematics();
    test_integer_kinematics_boundaries();
    test_integer_position_boundaries();
    test_biped_support();
    test_signed_fixed_point_and_clock_wrap();
    test_long_duration_and_integer_target();
    test_precision_and_rate_limits();
    test_two_leg_wrist_restart();
    test_four_leg_two_axis_wrist();
    test_discrete_steps();
    test_four_stage_discrete_wrist();
    test_fractional_step_timing_and_compact_storage();
    assert(disable_count > 4);
    puts("PASS: bounded integer motion, clock wrap, IK and supported step");
    return 0;
}

// End of file.
