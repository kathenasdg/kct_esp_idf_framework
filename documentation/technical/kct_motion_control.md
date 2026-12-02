<!--
File: kct_motion_control.md

Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.

License: GPL-3.0-or-later
-->

# Motion control

`kct_motion_control` helps an application plan and send smooth movements to
joints in a hand, arm, shoulder, hip, leg, foot, head or complete robot body.
It can also calculate simple arm and leg positions and prepare an assisted
biped step.

The component does **not** include a servo driver or a complete walking
balance system. Your application supplies the motor and sensor functions
suitable for its actual hardware. No motors are moved by default.

## Start with the simulator

Open the
[motion control test](../../userland_test_applications/motion_control_test/),
build it and run it with a supported LVGL 9 display. The application
shows two mechanical box sections with red pivots: a top view for sideways
wrist movement and a side view for up/down movement. Each commanded step
changes the active angle by exactly 1.8 degrees. Tap the blue SPEED button
to cycle through 1, 2, 5 or 10 steps per second while the simulation runs.
The green RESTART button resets both simulated axes. A separate task runs
the controller's updates every 20 ms. No physical motor GPIO is driven.

## How movement works

A joint has a name, body region, side, permitted angle range, maximum speed
and maximum acceleration. You can also specify its exact joint location,
for example a knee or elbow, without changing its body region. The
controller accepts up to 32 joints and queues up to eight movements.
At initialisation it allocates one block sized to the actual joint count,
including joint configurations, poses and queue destinations. Release
it using `deinitialize()`; the motion update loop never allocates.

A movement uses a fifth-order smooth curve so that its commanded speed and
acceleration start and finish at zero. Every joint in one movement shares
the same time interval. Requests outside travel, speed or acceleration
limits are rejected before any motor is commanded.

All motion angles use **signed integer millidegrees** (0.001 degree).
For example, `25500` means +25.5 degrees and `-30600` means -30.6
degrees. Joint position arrays, callbacks, limits and queued destinations
use `int32_t`. Speed is in millidegrees per second and acceleration in
millidegrees per second squared. No floating-point conversions occur in
the motion controller, including its inverse-kinematics solver.

Travel limits and destinations must already be whole millidegrees; no
rounding is performed. Conservative speed and acceleration checks may
reject a move near its declared limit: increase its duration if needed.

Call `kct_motion_control_update()` from **one application task** using a
monotonic millisecond clock. A 10-20 ms update interval is a sensible
starting point for many position-controlled servos. Choose the interval
for your hardware. The default watchdog stops the controller after a gap
larger than 100 ms. This is a software timing check, not a guarantee of
hard real-time operation.

ESP-IDF tasks and timers can be delayed by other work. Keep motor callbacks
short and avoid file access, network activity and logging inside the
control loop. Do not call the controller from two tasks at once.

## Discrete full-step movement and speed

For a stepper-style position demonstration, use
`kct_motion_control_move_joint_steps()` with a **signed integer step
count**. One full step always advances the joint by **1.8 degrees**:
positive steps increase the commanded angle and negative steps decrease
it. A typical 1.8-degree motor has 200 full steps per revolution.

Use `kct_motion_control_set_step_speed()` to select the commanded rate
in full steps per second (1 to 20). The default is 2 steps per second.
The rate can change while a step sequence runs, taking effect at the
next step. An integer phase accumulator carries leftover milliseconds to
reduce long-term step-rate drift; the controller still sends at most one
step demand per call to `update()`. Keep calling `update()` regularly from
the controller's owner task. Invalid rates, joint limits and excessive
configured speed or acceleration demands are rejected.

```c
// The controller is already initialised, calibrated and armed.
esp_err_t result = kct_motion_control_set_step_speed(&motion, 5u);
if(result == ESP_OK) {
    // 10 full steps move the selected joint by +18 degrees.
    result = kct_motion_control_move_joint_steps(&motion, 0u, 10);
}
```

This interface schedules **individual angular position demands**. It does
not generate electrical STEP pulses, provide microstepping or guarantee
that a real motor can follow an abrupt change in step rate. Connect a
physical stepper only through a motor driver that implements the required
pulse timing, ramping, limit protection and emergency stop. The existing
smooth duration-based `move_joint()`, `move_part()` and `move_pose()` calls
remain available and keep their original 0.001-degree interpolation.

## Simple application sequence

1. Create a zero-initialised `kct_motion_control` as static storage.
2. Describe the joints in an array.
3. Provide three functions: write a joint angle, enable the motor drives,
   and disable the drives.
4. Call `kct_motion_control_initialize()`.
5. Calibrate the physical robot independently. Read its **actual** angles,
   then call `kct_motion_control_set_current_pose()`.
6. Call `kct_motion_control_arm()`.
7. Use `kct_motion_control_move_joint()`, `move_part()` or `move_pose()`.
8. Call `kct_motion_control_update()` regularly from the same task.
9. Call `kct_motion_control_disarm()` or `deinitialize()` when finished.

The main functions are:

| Function | Purpose |
| --- | --- |
| `initialize` | Set up joint limits and motor driver functions |
| `set_feedback` | Supply optional joint and foot sensor readers |
| `set_current_pose` | Set independently measured joint positions |
| `arm` | Enable the motor drives after calibration |
| `move_joint` | Move one joint with a smooth timed trajectory |
| `move_joint_steps` | Queue full 1.8-degree steps for one joint |
| `set_step_speed` | Select full steps per second, including while moving |
| `move_part` | Move a hand, arm, hip, leg or other body area |
| `move_pose` | Move the complete body to a joint pose |
| `update` | Advance a planned movement using the current time |
| `get_pose` | Read the latest commanded joint angles |
| `emergency_stop` | Request motor disable and latch a fault |
| `clear_fault` | Reset a fault before new calibration and arming |
| `deinitialize` | Disable the drives and release controller state |

These names have the prefix `kct_motion_control_` in C. See the comments in
`components/kct_motion_control/include/kct_motion_control.h` for the full
function signatures.

## Example: request one movement

```c
// The controller is already initialised, calibrated and armed.
esp_err_t result = kct_motion_control_move_joint(&motion, 0,
    25000, 1500); // 25 degrees, in millidegrees.

if(result != ESP_OK) {
    // The movement was rejected. Do not assume it was started.
}
```

To move several joints together, pass a complete array to `move_pose()`.
To move a named body area, use `move_part()` with a part and side value.
The angle values for `move_part()` are millidegrees, in the order of
matching joints in the configuration array.

## Identify body regions and individual joints

`kct_motion_part` describes a **group** of joints, such as an arm or a leg.
`kct_motion_joint_location` describes the **individual joint**, such as
an elbow or knee. `kct_motion_side` identifies LEFT, RIGHT, CENTRE or
BOTH. Together these make a robot's configuration easier to recognise.

For example, the left knee can be configured as:

```c
kct_motion_joint_configuration knee = {
    .name = "left knee",
    .part = KCT_MOTION_PART_LEG,
    .side = KCT_MOTION_SIDE_LEFT,
    .location = KCT_MOTION_JOINT_KNEE,
    .minimum_millidegrees = -90000,
    .maximum_millidegrees = 90000,
    .maximum_speed_millidegrees_per_second = 90000,
    .maximum_acceleration_millidegrees_per_second_squared = 400000
};
```

Other joint locations include NECK, SHOULDER, ELBOW, WRIST, FINGER,
SPINE, WAIST, HIP, ANKLE and TOE. Location is optional; leaving it out
of a zero-initialised configuration means `KCT_MOTION_JOINT_UNSPECIFIED`.
Use distinct names such as
`left index finger base` when several joints share one location and side.

`move_part()` continues selecting joints by **region and side**, not by
location. `KCT_MOTION_PART_BODY` remains a wildcard for all body regions
when requesting a movement. The biped planner still groups hip joints
under `KCT_MOTION_PART_HIP` and knee joints under `KCT_MOTION_PART_LEG`.
Do not replace those regions with individual joint locations.

Invalid region, side and location values are rejected during controller
initialisation. The movement API also rejects invalid region and side
values, including negative enum values.

## Arms and legs

`kct_motion_control_solve_two_link()` calculates two joint angles for a
simple flat arm or leg. It uses segment lengths in millimetres. The target
point has positive x forwards and positive y downwards. The joint angles
are in signed millidegrees relative to the downwards direction.

The solver uses fixed-point integer trigonometry to find arm and leg
angles, returned as millidegrees. Link lengths and target coordinates
are integer millimetres. It runs only when planning a move, not on
every update, and rejects unreachable or singular positions.
Each motor still needs its own calibration, angle limits and direction
mapping. It is not a general 3D
arm solver and does not check collisions.

## Biped stepping

`kct_motion_control_plan_biped_step()` makes a two-stage swing for the
selected leg: lift and move forwards, then lower the foot. The other leg
keeps its planned joint positions. A foot-support reader must confirm
that the standing foot is supported; the check is repeated at each
update. If support is lost, a fault is latched and the drives are told
to stop.

**This is a gait building block, not autonomous walking.** It does not
estimate the centre of mass, control balance, detect obstacles or make
a falling robot safe. Use it only with an external balance controller,
real sensors, a supported test rig and appropriate safety equipment.

## Safety and limits

- Use a separate physical emergency stop that removes motor power.
- Calibrate actual joint positions before arming. Never guess them.
- Install mechanical end stops and use drive current and torque limits.
- Use position feedback when the actuator needs it. A configured
  tracking-error limit is checked when a sensor reader is supplied.
- A lost control update, a failed motor write or invalid sensor reading
  latches a fault and requests motor disable.
- After a fault, clear it, confirm the drives are disabled, measure
  actual joint positions again and arm explicitly.
- Treat `get_pose()` as a **commanded** pose, not proof of real position.
- A failed software disable cannot replace physical motor-power removal.
- Never use this version on a person or a free-standing robot without
  independent safety analysis and hardware testing.

Queue storage is allocated once when the controller is initialised, so
there is no allocation or allocation failure in the update loop. When all
eight queue entries are occupied, new moves
return `ESP_ERR_NO_MEM`. Bad movement requests return
`ESP_ERR_INVALID_ARG`; a missed update returns `ESP_ERR_TIMEOUT`.

<!-- End of file. -->
