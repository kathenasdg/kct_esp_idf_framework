#
# File: readme_build.txt
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
#

LVGL COLORWORKS - BUILD OPTIONS
==============================

Purpose
-------
A continuously running LVGL 9 fireworks demonstration. Coloured rockets
rise above a night-time skyline, burst into sparks and repeat in groups of
2, 4, 6 and 8. A new group launches approximately every two seconds.

The upper-right Refresh counter reports completed LVGL redraws per second.
One redraw can involve several display transfers, but it counts as one
frame. This is not the application's loop rate or the panel's hardware
refresh rate. A low reading can be normal when little needs redrawing.

Hardware
--------
Both profiles default to generic. The commands below select the Guition
JC4827W543C profiles and ESP32-S3 target. Choose different device and MCU-board
profiles only when they match the wiring of your own board. The display
must be at least 240 x 180 pixels. No SD card or external audio is needed.

Build commands
--------------
Activate the ESP-IDF environment, then run these commands from this
application directory:

  idf.py set-target esp32s3
  idf.py -DKCT_DEVICE_CONFIGURATION_DEVICE=guition_jc4827w543c \
      -DKCT_MCU_CONTROLLER_BOARDS_DEVICE=guition_jc4827w543c build
  idf.py -p PORT flash monitor

Replace PORT with your board's serial port. If using different hardware,
select the correct ESP-IDF target and both corresponding YAML profiles.
See ../../documentation/technical/kct_build_configuration.md for details.

Debug and Release
-----------------
Debug is the default. For a performance-optimised Release build, run:

  idf.py -DKCT_BUILD_TYPE=release build

To return to Debug, run:

  idf.py -DKCT_BUILD_TYPE=debug build

Release uses a separate sdkconfig.release file, so settings saved in Debug
do not automatically carry across. Release uses -O2 optimisation for both
the application and bootloader.

Main task stack
---------------
The LVGL rendering loop runs on the main task. This example requests a
24576-byte stack in sdkconfig.defaults and checks the effective value at
CMake configuration time. A saved sdkconfig or sdkconfig.release can
override that default.

If CMake reports an insufficient stack, select the current build mode and
run idf.py menuconfig. Under ESP System Settings, increase Main task
stack size to at least 24576 bytes and rebuild. The example prints the
remaining stack space to the serial monitor after its second rocket salvo.

What to expect
--------------
The scene starts automatically: a dark sky, a city skyline, colourful
rocket trails and sparks. The counter at the upper left shows the number
of rockets in the current group; the Refresh counter is at the upper
right. The demonstration has no buttons and does not require touch input.

LVGL 9 is supplied by the ESP-IDF Component Manager; the first build may
require internet access to obtain dependencies. See the existing
../../documentation/technical/kct_lvgl_system.md guide for more details.

# End of file.
