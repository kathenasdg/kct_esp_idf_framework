///
/// @file kct_motion_kinematics.c
///
/// @brief Integer two-link solver and bounded assisted leg-swing planner.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <stdint.h>
#include <string.h>

#include "kct_motion_control.h"
#include "kct_motion_internal.h"

/// @brief Fixed-point scale used for trigonometric ratios.
/// @details Q20 precision makes millidegree outputs practical without
/// floating-point arithmetic. Keep lengths <= 100000 mm so all products
/// remain safely inside signed 64-bit intermediates.
enum {
    KCT_MOTION_TRIG_SCALE = 1048576,
    KCT_MOTION_MAX_LINK_MM = 100000
};

/// @brief Calculate floor(sqrt(value)) using unsigned integer arithmetic.
/// @details The binary restoring algorithm uses no division or libm calls.
static uint64_t kct_motion_isqrt(uint64_t value)
{
    uint64_t result = 0u;
    uint64_t bit = UINT64_C(1) << 62;
    while(bit > value) {
        bit >>= 2;
    }
    while(bit > 0u) {
        if(value >= result + bit) {
            value -= result + bit;
            result = (result >> 1) + bit;
        } else {
            result >>= 1;
        }
        bit >>= 2;
    }
    return result;
}

/// @brief Find atan2(y, x) in signed integer millidegrees.
/// @details Vectoring CORDIC needs additions and arithmetic shifts only.
/// The table values are atan(2^-index) rounded to one millidegree.
/// Millidegree rounding bounds the result to a few millidegrees.
static int32_t kct_motion_atan2(int64_t y, int64_t x)
{
    static const uint16_t angles[] = {
        45000u, 26565u, 14036u, 7125u, 3576u, 1790u,
        895u, 448u, 224u, 112u, 56u, 28u, 14u, 7u, 3u, 2u, 1u
    };
    if(x == 0 && y == 0) {
        return 0;
    }
    // Small vectors lose significant bits in CORDIC right shifts.
    // Normalise the largest component into a consistent fixed-point
    // range; ratio and hence angle are unchanged by a common scaling.
    int64_t largest_x = x < 0 ? -x : x;
    int64_t largest_y = y < 0 ? -y : y;
    int64_t largest = largest_x > largest_y ? largest_x : largest_y;
    // A count-leading-zero instruction replaces the repeated shifts.
    // Normalising to bit 30 gives enough fractional precision for the
    // 17 CORDIC iterations, with ample room for subsequent vector growth.
    unsigned int leading = (unsigned int)__builtin_clzll(
        (unsigned long long)largest);
    if(leading > 33u) {
        unsigned int shift = leading - 33u;
        x *= INT64_C(1) << shift;
        y *= INT64_C(1) << shift;
    } else if(leading < 33u) {
        unsigned int shift = 33u - leading;
        // Division, rather than signed right shift, preserves truncation
        // towards zero for negative coordinates on every C compiler.
        x /= INT64_C(1) << shift;
        y /= INT64_C(1) << shift;
    }
    int32_t result = 0;
    if(x < 0) {
        // Shift the negative-X half-plane to positive X. Preserve the
        // original Y sign when choosing the principal angle branch.
        result = y >= 0 ? 180000 : -180000;
        x = -x;
        y = -y;
    }
    for(size_t index = 0; index < sizeof angles / sizeof angles[0];
        index++) {
        int64_t old_x = x;
        if(y > 0) {
            x += y >> index;
            y -= old_x >> index;
            result += angles[index];
        } else if(y < 0) {
            x -= y >> index;
            y += old_x >> index;
            result -= angles[index];
        } else {
            break;
        }
    }
    return result;
}

esp_err_t kct_motion_control_solve_two_link(
    const kct_motion_two_link *limb, int32_t x_mm, int32_t y_mm,
    int32_t *root_millidegrees, int32_t *bend_millidegrees)
{
    if(limb == NULL || root_millidegrees == NULL ||
        bend_millidegrees == NULL || limb->first_length_millimetres <= 0 ||
        limb->second_length_millimetres <= 0 ||
        limb->first_length_millimetres > KCT_MOTION_MAX_LINK_MM ||
        limb->second_length_millimetres > KCT_MOTION_MAX_LINK_MM ||
        x_mm < -KCT_MOTION_MAX_LINK_MM * 2 ||
        x_mm > KCT_MOTION_MAX_LINK_MM * 2 ||
        y_mm < -KCT_MOTION_MAX_LINK_MM * 2 ||
        y_mm > KCT_MOTION_MAX_LINK_MM * 2) {
        return ESP_ERR_INVALID_ARG;
    }

    int64_t first = limb->first_length_millimetres;
    int64_t second = limb->second_length_millimetres;
    int64_t radius_squared = (int64_t)x_mm * x_mm +
        (int64_t)y_mm * y_mm;
    int64_t maximum = first + second;
    int64_t minimum = first > second ? first - second : second - first;
    // Reject out-of-reach points and the exactly straight or folded
    // singularities before evaluating the cosine rule.
    if(radius_squared <= minimum * minimum ||
        radius_squared >= maximum * maximum) {
        return ESP_ERR_INVALID_ARG;
    }

    int64_t numerator = radius_squared - first * first -
        second * second;
    int64_t denominator = 2 * first * second;
    int64_t cosine = numerator * KCT_MOTION_TRIG_SCALE / denominator;
    if(cosine <= -KCT_MOTION_TRIG_SCALE ||
        cosine >= KCT_MOTION_TRIG_SCALE) {
        return ESP_ERR_INVALID_ARG;
    }

    uint64_t sine_squared =
        (uint64_t)KCT_MOTION_TRIG_SCALE * KCT_MOTION_TRIG_SCALE -
        (uint64_t)(cosine * cosine);
    int64_t sine = (int64_t)kct_motion_isqrt(sine_squared);
    if(!limb->positive_bend) {
        sine = -sine;
    }

    // atan2(sin(bend), cos(bend)) gives the signed knee/elbow angle.
    // Subtract the second-link contribution from the foot direction to
    // obtain the root-joint angle. Both are signed millidegrees.
    int32_t bend = kct_motion_atan2(sine, cosine);
    int32_t direction = kct_motion_atan2(x_mm, y_mm);
    int32_t offset = kct_motion_atan2(second * sine,
        first * KCT_MOTION_TRIG_SCALE + second * cosine);
    int64_t root = (int64_t)direction - offset;
    // An atan2 difference may cross the principal-angle boundary.
    // Normalise rather than rejecting a physically reachable pose.
    if(root > 180000) {
        root -= 360000;
    } else if(root < -180000) {
        root += 360000;
    }
    *root_millidegrees = (int32_t)root;
    *bend_millidegrees = bend;
    return ESP_OK;
}

/// @brief Read the destination of the last planned movement.
static const int32_t *kct_motion_biped_reference(
    const kct_motion_control *control)
{
    if(control->queue_count > 0) {
        size_t index = (control->queue_head + control->queue_count - 1u) %
            control->queue_capacity;
        return control->queue[index].destination_millidegrees;
    }
    if(control->segment_active) {
        return control->active_segment.destination_millidegrees;
    }
    return control->current_millidegrees;
}

esp_err_t kct_motion_control_plan_biped_step(
    kct_motion_control *control, const kct_motion_biped *body,
    kct_motion_side moving_leg, int32_t step_mm, int32_t lift_mm,
    uint32_t duration_milliseconds)
{
    if(control == NULL || body == NULL ||
        (control->state != KCT_MOTION_STATE_READY &&
        control->state != KCT_MOTION_STATE_MOVING) ||
        (moving_leg != KCT_MOTION_SIDE_LEFT &&
        moving_leg != KCT_MOTION_SIDE_RIGHT) ||
        control->read_support == NULL ||
        control->queue_count > control->queue_capacity - 2u ||
        duration_milliseconds < 40u ||
        duration_milliseconds > KCT_MOTION_MAX_DURATION_MILLISECONDS ||
        step_mm < -KCT_MOTION_MAX_LINK_MM * 2 ||
        step_mm > KCT_MOTION_MAX_LINK_MM * 2 ||
        lift_mm <= 0 || lift_mm > KCT_MOTION_MAX_LINK_MM * 2 ||
        body->standing_foot_distance_millimetres <= lift_mm ||
        body->standing_foot_distance_millimetres > KCT_MOTION_MAX_LINK_MM * 2) {
        return ESP_ERR_INVALID_ARG;
    }

    const kct_motion_two_link *moving = moving_leg ==
        KCT_MOTION_SIDE_LEFT ? &body->left_leg : &body->right_leg;
    const kct_motion_two_link *standing = moving_leg ==
        KCT_MOTION_SIDE_LEFT ? &body->right_leg : &body->left_leg;
    if(moving->root_joint_index >= control->joint_count ||
        moving->bend_joint_index >= control->joint_count ||
        standing->root_joint_index >= control->joint_count ||
        standing->bend_joint_index >= control->joint_count ||
        moving->root_joint_index == moving->bend_joint_index ||
        moving->root_joint_index == standing->root_joint_index ||
        moving->bend_joint_index == standing->bend_joint_index ||
        moving->root_joint_index == standing->bend_joint_index ||
        moving->bend_joint_index == standing->root_joint_index ||
        control->joints[moving->root_joint_index].part != KCT_MOTION_PART_HIP ||
        control->joints[moving->bend_joint_index].part != KCT_MOTION_PART_LEG ||
        control->joints[moving->root_joint_index].side != moving_leg ||
        control->joints[moving->bend_joint_index].side != moving_leg) {
        return ESP_ERR_INVALID_ARG;
    }

    kct_motion_support needed = moving_leg == KCT_MOTION_SIDE_LEFT ?
        KCT_MOTION_SUPPORT_RIGHT : KCT_MOTION_SUPPORT_LEFT;
    kct_motion_support observed = KCT_MOTION_SUPPORT_NONE;
    if(control->read_support(&observed) != ESP_OK ||
        (observed != needed && observed != KCT_MOTION_SUPPORT_BOTH)) {
        return ESP_ERR_INVALID_STATE;
    }

    // Use integer millimetres throughout. The midpoint divides the
    // requested horizontal displacement towards zero, deterministically.
    int32_t lifted_root = 0;
    int32_t lifted_bend = 0;
    int32_t landed_root = 0;
    int32_t landed_bend = 0;
    int32_t distance = body->standing_foot_distance_millimetres;
    if(kct_motion_control_solve_two_link(moving, step_mm / 2,
        distance - lift_mm, &lifted_root, &lifted_bend) != ESP_OK ||
        kct_motion_control_solve_two_link(moving, step_mm, distance,
            &landed_root, &landed_bend) != ESP_OK) {
        return ESP_ERR_INVALID_ARG;
    }

    int32_t lifted[KCT_MOTION_MAX_JOINTS];
    int32_t landed[KCT_MOTION_MAX_JOINTS];
    const int32_t *reference = kct_motion_biped_reference(control);
    memcpy(lifted, reference, control->joint_count * sizeof(int32_t));
    memcpy(landed, reference, control->joint_count * sizeof(int32_t));
    lifted[moving->root_joint_index] = lifted_root;
    lifted[moving->bend_joint_index] = lifted_bend;
    landed[moving->root_joint_index] = landed_root;
    landed[moving->bend_joint_index] = landed_bend;
    uint32_t first_milliseconds = duration_milliseconds / 2u;
    uint32_t second_milliseconds = duration_milliseconds - first_milliseconds;

    // Validate both poses before committing either one to the queue.
    if(kct_motion_validate_segment(control, reference,
        lifted, first_milliseconds) != ESP_OK ||
        kct_motion_validate_segment(control, lifted,
            landed, second_milliseconds) != ESP_OK) {
        return ESP_ERR_INVALID_ARG;
    }

    size_t first = (control->queue_head + control->queue_count) %
        control->queue_capacity;
    size_t second = (first + 1u) % control->queue_capacity;
    // Preserve the permanent backing pointers for both queue slots.
    // Clearing a slot structure would orphan its destination allocation.
    control->queue[first].discrete_step_movement = false;
    control->queue[second].discrete_step_movement = false;
    control->queue[first].step_joint_index = 0u;
    control->queue[second].step_joint_index = 0u;
    control->queue[first].signed_steps = 0;
    control->queue[second].signed_steps = 0;
    memcpy(control->queue[first].destination_millidegrees, lifted,
        control->joint_count * sizeof(int32_t));
    memcpy(control->queue[second].destination_millidegrees, landed,
        control->joint_count * sizeof(int32_t));
    control->queue[first].duration_milliseconds= first_milliseconds;
    control->queue[second].duration_milliseconds = second_milliseconds;
    control->queue[first].check_support = true;
    control->queue[second].check_support = true;
    control->queue[first].required_support = needed;
    control->queue[second].required_support = needed;
    control->queue_count += 2u;

    return ESP_OK;
}

// End of file.
