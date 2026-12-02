///
/// @file kct_motion_control.h
///
/// @brief Bounded joint and body motion for small robotic devices.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

/// @brief Bounded capacities; backing storage is allocated only at startup.
enum {
    KCT_MOTION_MAX_JOINTS = 32,
    KCT_MOTION_QUEUE_LENGTH = 8,
    KCT_MOTION_MAX_DURATION_MILLISECONDS = 60000,
    KCT_MOTION_DEFAULT_WATCHDOG_MILLISECONDS = 100,
    KCT_MOTION_MILLIDEGREES_PER_DEGREE = 1000,
    KCT_MOTION_STEP_MILLIDEGREES = 1800,
    KCT_MOTION_MIN_STEP_SPEED = 1,
    KCT_MOTION_MAX_STEP_SPEED = 20
};

/// @brief Group joints by body area for regional movement requests.
/// @details BODY is the
/// wildcard for move_part(), not a specific anatomical joint.
typedef enum {
    KCT_MOTION_PART_HAND,
    KCT_MOTION_PART_WRIST,
    KCT_MOTION_PART_ARM,
    KCT_MOTION_PART_SHOULDER,
    KCT_MOTION_PART_HEAD,
    KCT_MOTION_PART_TORSO,
    KCT_MOTION_PART_HIP,
    KCT_MOTION_PART_LEG,
    KCT_MOTION_PART_FOOT,
    KCT_MOTION_PART_BODY
} kct_motion_part;

/// @brief Identify the anatomical location of one joint.
/// @details This is optional and complements the broader body region.
/// UNSPECIFIED is zero so existing zero-initialised configurations work.
/// Use the joint name to distinguish several joints at one location,
/// for example individual fingers or multiple shoulder rotation axes.
typedef enum {
    KCT_MOTION_JOINT_UNSPECIFIED,
    KCT_MOTION_JOINT_NECK,
    KCT_MOTION_JOINT_SHOULDER,
    KCT_MOTION_JOINT_ELBOW,
    KCT_MOTION_JOINT_WRIST,
    KCT_MOTION_JOINT_FINGER,
    KCT_MOTION_JOINT_SPINE,
    KCT_MOTION_JOINT_WAIST,
    KCT_MOTION_JOINT_HIP,
    KCT_MOTION_JOINT_KNEE,
    KCT_MOTION_JOINT_ANKLE,
    KCT_MOTION_JOINT_TOE
} kct_motion_joint_location;

/// @brief Describe the side of the body.
typedef enum {
    KCT_MOTION_SIDE_CENTRE,
    KCT_MOTION_SIDE_LEFT,
    KCT_MOTION_SIDE_RIGHT,
    KCT_MOTION_SIDE_BOTH
} kct_motion_side;

/// @brief Describe where a walking robot is supported.
typedef enum {
    KCT_MOTION_SUPPORT_NONE,
    KCT_MOTION_SUPPORT_LEFT,
    KCT_MOTION_SUPPORT_RIGHT,
    KCT_MOTION_SUPPORT_BOTH
} kct_motion_support;

/// @brief Indicate the current controller state.
typedef enum {
    KCT_MOTION_STATE_UNINITIALISED,
    KCT_MOTION_STATE_NEEDS_POSITION,
    KCT_MOTION_STATE_DISARMED,
    KCT_MOTION_STATE_READY,
    KCT_MOTION_STATE_MOVING,
    KCT_MOTION_STATE_FAULT
} kct_motion_state;

/// @brief Describe one joint, its body group and its safe limits.
/// @details Every angle is a signed integer in millidegrees (1/1000 degree).
/// Rates use millidegrees/second; acceleration uses millidegrees/second
/// squared. A tracking tolerance of zero disables feedback checking.
/// The region and side control grouping; location identifies the joint more
/// precisely. Use the name for multiple axes at the same location.
typedef struct {
    char name[24];
    kct_motion_part part;
    kct_motion_side side;
    int32_t minimum_millidegrees;
    int32_t maximum_millidegrees;
    int32_t maximum_speed_millidegrees_per_second;
    int32_t maximum_acceleration_millidegrees_per_second_squared;
    int32_t permitted_tracking_error_millidegrees;
    // Optional precise identity. Omitting this field means UNSPECIFIED.
    // Keep part and side for existing group movement and biped planning.
    kct_motion_joint_location location;
} kct_motion_joint_configuration;

/// @brief Write one joint demand to the application's motor driver.
/// @note This callback must be short and non-blocking where possible.
typedef esp_err_t (*kct_motion_write_joint)(size_t index,
    int32_t position_millidegrees);

/// @brief Allow the motor driver to energise after checks have passed.
typedef esp_err_t (*kct_motion_enable_drives)(void);

/// @brief Disable all drives after a fault or when disarming.
/// @warning External hardwired motor-power protection is still required.
typedef esp_err_t (*kct_motion_disable_drives)(void);

/// @brief Read a real joint angle for optional position checking.
typedef esp_err_t (*kct_motion_read_joint)(size_t index,
    int32_t *measured_millidegrees);

/// @brief Read foot contact or an external support-state controller.
typedef esp_err_t (*kct_motion_read_support)(
    kct_motion_support *support);

/// @brief One bounded movement to a complete joint pose.
typedef struct {
    // Borrowed from the controller's one-time allocation; never free here.
    int32_t *destination_millidegrees;
    uint32_t duration_milliseconds;
    kct_motion_support required_support;
    size_t step_joint_index;
    int32_t signed_steps;
    bool check_support;
    // Discrete movement requests use exactly 1.8 degrees per step.
    // Ordinary timed segments leave these fields zero-initialised.
    bool discrete_step_movement;
} kct_motion_segment;

/// @brief Describe a two-segment arm or leg in one flat plane.
/// @details Horizontal x is positive forwards. Vertical y is positive
/// downwards. Joint angles are relative to the downwards axis. A positive
/// bend uses the positive knee or elbow direction.
typedef struct {
    size_t root_joint_index;
    size_t bend_joint_index;
    int32_t first_length_millimetres;
    int32_t second_length_millimetres;
    bool positive_bend;
} kct_motion_two_link;

/// @brief Describe two legs for an assisted biped swing.
/// @note This does not provide balance or obstacle avoidance.
typedef struct {
    kct_motion_two_link left_leg;
    kct_motion_two_link right_leg;
    int32_t standing_foot_distance_millimetres;
} kct_motion_biped;

/// @brief Joint-count-sized state owned by the application.
/// @details Initialisation makes one bounded allocation for all joint data,
/// poses and the movement queue; updates, arming and planning never allocate.
/// Release the allocation with deinitialize() after disabling the drives.
/// @warning One task owns this object. Do not call the APIs concurrently.
typedef struct {
    kct_motion_joint_configuration *joints;
    // These arrays contain precisely joint_count signed millidegrees.
    int32_t *current_millidegrees;
    int32_t *start_millidegrees;
    int32_t *target_millidegrees;
    kct_motion_segment active_segment;
    kct_motion_segment *queue;
    // This is the sole allocation owner. All other pointers borrow it.
    uint8_t *storage;
    size_t joint_count;
    size_t queue_capacity;
    size_t queue_head;
    size_t queue_count;
    uint32_t segment_start_milliseconds;
    // Step movements use a per-step clock, not fractional interpolation.
    // The configured rate can be changed while a step move is active.
    uint32_t step_last_milliseconds;
    // Fractional step credit in thousandths; carries timing remainder.
    uint32_t step_phase_thousandths;
    uint32_t step_rate_steps_per_second;
    uint32_t step_count_done;
    // Never permit fixed-point rounding to reverse a movement.
    uint32_t last_smooth_fraction;
    uint64_t segment_reciprocal;
    uint32_t last_update_milliseconds;
    uint32_t maximum_tick_gap_milliseconds;
    kct_motion_write_joint write_joint;
    kct_motion_enable_drives enable_drives;
    kct_motion_disable_drives disable_drives;
    kct_motion_read_joint read_joint;
    kct_motion_read_support read_support;
    kct_motion_state state;
    bool calibrated;
    bool clock_started;
    bool segment_active;
    bool updating;
} kct_motion_control;

/// @brief Create a controller using borrowed driver functions.
/// @details Allocates joint-count-sized storage once; call deinitialize()
/// to return it. No motors move until a measured pose is supplied,
/// arms the drives, queues a movement and calls update() regularly.
esp_err_t kct_motion_control_initialize(kct_motion_control *control,
    const kct_motion_joint_configuration *joints, size_t joint_count,
    kct_motion_write_joint write_joint,
    kct_motion_enable_drives enable_drives,
    kct_motion_disable_drives disable_drives);

/// @brief Initialise with a queue capacity of 2 through 8 segments.
esp_err_t kct_motion_control_initialize_with_queue_capacity(
    kct_motion_control *control,
    const kct_motion_joint_configuration *joints, size_t joint_count,
    kct_motion_write_joint write_joint,
    kct_motion_enable_drives enable_drives,
    kct_motion_disable_drives disable_drives, size_t queue_capacity);

/// @brief Set optional position and foot-support sensor functions.
/// @note Configure these while the controller is disarmed.
esp_err_t kct_motion_control_set_feedback(kct_motion_control *control,
    kct_motion_read_joint read_joint,
    kct_motion_read_support read_support);

/// @brief Set the largest permitted interval between update calls.
/// @note Set before arming. A missed deadline latches a fault.
esp_err_t kct_motion_control_set_watchdog(kct_motion_control *control,
    uint32_t maximum_gap_milliseconds);

/// @brief Supply measured signed millidegree angles after calibration.
/// @warning Never use desired or assumed positions as sensor readings.
esp_err_t kct_motion_control_set_current_pose(kct_motion_control *control,
    const int32_t *measured_millidegrees, size_t count);

/// @brief Arm the motor driver after calibration and checks.
esp_err_t kct_motion_control_arm(kct_motion_control *control);

/// @brief Disable the drives and discard planned movements.
esp_err_t kct_motion_control_disarm(kct_motion_control *control);

/// @brief Latch a fault and ask the drive to remove motor power.
esp_err_t kct_motion_control_emergency_stop(kct_motion_control *control);

/// @brief Reset a fault only while the drives are disabled.
/// @note New measured positions must be provided before re-arming.
esp_err_t kct_motion_control_clear_fault(kct_motion_control *control);

/// @brief Queue a timed pose in signed integer millidegrees.
esp_err_t kct_motion_control_move_pose(kct_motion_control *control,
    const int32_t *destination_millidegrees, size_t count,
    uint32_t duration_milliseconds);

/// @brief Queue a move for one joint, leaving the others unchanged.
esp_err_t kct_motion_control_move_joint(kct_motion_control *control,
    size_t joint, int32_t destination_millidegrees, uint32_t duration_milliseconds);

/// @brief Change the commanded rate for discrete step movements.
/// @details One full step is 1.8 degrees; the rate is in steps/second.
/// Allowed rates are 1 to 20 steps/second. Changing the rate while
/// moving takes effect at the next step. The driver must still provide
/// suitable motor pulse generation and external safety protection.
/// @note Call only from the task which owns the controller.
esp_err_t kct_motion_control_set_step_speed(kct_motion_control *control,
    uint32_t steps_per_second);

/// @brief Queue a signed number of exact 1.8-degree steps for one joint.
/// @details Positive counts increase the angle; negative counts decrease
/// it. The move starts from the last queued destination. Other joints
/// remain stationary. Unlike the smooth timed API, this sends discrete
/// positions to the motor-driver callback at the selected rate.
/// @warning This is a position-demand scheduler, not a hardware STEP
/// pulse generator. Use a driver with appropriate pulse timing and
/// acceleration protection before connecting a physical stepper motor.
esp_err_t kct_motion_control_move_joint_steps(
    kct_motion_control *control, size_t joint, int32_t signed_steps);

/// @brief Queue a movement for one named body area and side.
/// @details Targets follow the order of matching configured joints.
esp_err_t kct_motion_control_move_part(kct_motion_control *control,
    kct_motion_part part, kct_motion_side side,
    const int32_t *destination_millidegrees, size_t count,
    uint32_t duration_milliseconds);

/// @brief Solve two-link geometry using integer millimetres and angles.
/// @details Outputs signed millidegrees. Returns an error for unreachable
/// positions and near-straight/folded singularities. Planning uses bounded
/// fixed-point integer trigonometry; it never uses floating point.
esp_err_t kct_motion_control_solve_two_link(
    const kct_motion_two_link *limb, int32_t x_mm, int32_t y_mm,
    int32_t *root_millidegrees, int32_t *bend_millidegrees);

/// @brief Queue a supported, two-stage leg swing for a walking prototype.
/// @details An outside balance controller must confirm the standing foot.
/// This function does not control the torso, centre of mass or obstacles.
/// A foot-support callback is required and checked throughout the movement.
/// This is not safe for free-standing or human-carrying robots.
esp_err_t kct_motion_control_plan_biped_step(
    kct_motion_control *control, const kct_motion_biped *body,
    kct_motion_side moving_leg, int32_t step_mm, int32_t lift_mm,
    uint32_t duration_milliseconds);

/// @brief Calculate and send bounded joint commands at a regular interval.
/// @details Use a monotonic millisecond clock from one application task.
/// This does not create a task or perform allocations. The timing is
/// best-effort and is subject to the chosen hardware and scheduler.
esp_err_t kct_motion_control_update(kct_motion_control *control,
    uint32_t now_milliseconds);

/// @brief Report state or integer millidegree positions without I/O.
kct_motion_state kct_motion_control_get_state(
    const kct_motion_control *control);
esp_err_t kct_motion_control_get_pose(const kct_motion_control *control,
    int32_t *position_millidegrees, size_t count);

/// @brief Disable and release an application-owned controller.
esp_err_t kct_motion_control_deinitialize(kct_motion_control *control);

// End of file.
