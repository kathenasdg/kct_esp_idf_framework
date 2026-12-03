#
# File: readme_build.txt
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
#

KCT MOTION CONTROL LVGL TEST - BUILD OPTIONS
============================================

Purpose
-------
Displays two independent axes of a simulated left wrist using mechanical
box sections, rather than human body graphics. The red pivots identify the
fixed joint centres and the blue rectangular sections show movement.

The TOP view (left) shows sideways wrist movement, as seen from above:
  0 to +30.6 degrees (17 positive steps), then +30.6 to -30.6 degrees
  (34 negative steps).

The SIDE view (right) shows up/down movement, as seen from the side:
  0 to -30.6 degrees (17 negative steps), then -30.6 to +30.6 degrees
  (34 positive steps).

Each full step is 1.8 degrees. The moving box visibly jumps once per
commanded step rather than gliding between fractions of a degree.
Both views represent independent simulated joint axes: one holds its
position while the other moves. The blue position bar indicates the
active axis, with zero at its centre. The angle label also shows the
signed number of full steps from zero. The direction label shows positive
or negative movement. The elapsed timer and position are updated when
steps occur and at least once per second while the simulation runs.

Tap the blue SPEED button in the bottom-left to cycle between 1, 2, 5
and 10 steps per second. Changes affect the next commanded step during
movement, so the total simulation time depends on the selected speeds.
The default is 2 steps per second. For a constant rate, all four stages
contain 102 commanded steps, lasting approximately 102, 51, 20.4 or
10.2 seconds respectively, plus control-task scheduling overhead.

This test NEVER drives a physical motor or changes its GPIO output.
It uses simulated motor functions and cannot measure a real joint angle.
The shown position is a simulated command, not sensor feedback.
Internally, controller positions and drive callbacks use integer
millidegrees (1/1000 degree). Only the graphical presentation converts
them into integer degrees and tenths for the on-screen labels and
uses fixed-point table values when drawing the moving sections.
The green RESTART button in the bottom-right resets both axes and the
elapsed clock, then starts the four-stage sequence again using the
currently selected speed. It works during movement or after completion.

Requirements
------------
ESP-IDF 6.1, a supported ESP32 board and a configured display with LVGL 9.
Both profiles default to generic. Select matching hardware explicitly.
A screen of at least 240 by 180 pixels is required.
No SD card, speaker or motor hardware is required.

The LVGL renderer requires at least 16384 bytes for the main task stack.
The application reserves this in sdkconfig.defaults and rejects a smaller
value in an existing sdkconfig. The 20 ms motion simulation runs in a
separate FreeRTOS task so display refreshes do not hold up its watchdog.
The simulation state and LVGL point arrays are owned by a single
application context, allocated at startup and released at shutdown.

Build commands
--------------
With ESP-IDF activated, run these commands from this directory:

  idf.py set-target esp32s3
  idf.py -DKCT_DEVICE_CONFIGURATION_DEVICE=guition_jc4827w543c \
      -DKCT_MCU_CONTROLLER_BOARDS_DEVICE=guition_jc4827w543c build
  idf.py -p PORT flash monitor

Replace PORT with the actual serial port. The chip target must match the
selected board. For a different supported display and board pair, select
both profiles when building:

  idf.py -DKCT_DEVICE_CONFIGURATION_DEVICE=your_display \
      -DKCT_MCU_CONTROLLER_BOARDS_DEVICE=your_board build

Build mode
----------
Debug is the default. To choose Release:

  idf.py -DKCT_BUILD_TYPE=release build

To choose Debug again:

  idf.py -DKCT_BUILD_TYPE=debug build

What to expect
--------------
JOINT: LEFT WRIST appears in the upper-left corner (L WRIST on smaller
screens) and DIRECTION appears in the upper-right corner. The diagram
labels identify TOP for sideways movement and SIDE for up/down movement.
The moving box in the active view rotates at the red pivot, while the
other view holds its last angle. The position shows the active view name
and signed degrees. The elapsed time depends on the selected speed.
The controller itself updates every 20 ms in a separate FreeRTOS task.
This demonstration schedules position demands only: an actual stepper
motor also needs a tested pulse-generating driver, appropriate acceleration
control, live feedback where applicable and independent safety protection.
MOVEMENT COMPLETE appears after the top axis reaches -30.6 degrees and
the side axis reaches +30.6 degrees. The final positions stay on screen until
RESTART is pressed.

If LVGL fails to initialise, check the selected device and MCU profiles,
display wiring, LVGL dependency and main-task stack size.
The ESP-IDF component manager downloads LVGL on the first build.

To move real motors, replace the simulation with a verified driver, live
position feedback, motor power isolation and an independent emergency stop.
Read ../../documentation/technical/kct_motion_control.md before doing so.

# End of file.
