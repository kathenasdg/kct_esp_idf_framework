#
# File: readme_build.txt
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
#

KCT LVGL 9 STOP BUTTON - BUILD OPTIONS
=====================================

Purpose
-------
Draw a large green STOP button on the touch screen. When pressed, the button
turns red and says STOPPED. This is a visual test only, not a safety switch.

Hardware
--------
Both profiles default to generic. Select matching hardware explicitly.
The board must have a working KCT display and touch configuration.
An SD card is not required.

LVGL main task stack
--------------------
LVGL draws in the main application task. This example sets its stack to
16384 bytes in sdkconfig.defaults. That gives the software renderer extra
space for drawing widgets, but still needs checking on real hardware.

An existing sdkconfig or sdkconfig.release can override the defaults.
If CMake reports that the stack is too small, run idf.py menuconfig, open
ESP System Settings, change Main task stack size to at least 16384 bytes,
and rebuild. Repeat for Release if it has an old sdkconfig.release file.

The application reports the smallest remaining main task stack after its
first drawing update and after the STOP button is pressed. If the reported
free stack is below 2048 bytes, increase the stack size and test again.
It also prints the duration of the first update and the button update.
Use these readings to compare redraw performance on the actual display.
The test uses a flat button, avoiding costly rounded-corner and shadow
rendering when its colour changes.

Build commands
--------------
Activate ESP-IDF, then run these commands from this directory:

  idf.py set-target esp32s3
  idf.py -DKCT_DEVICE_CONFIGURATION_DEVICE=guition_jc4827w543c \
      -DKCT_MCU_CONTROLLER_BOARDS_DEVICE=guition_jc4827w543c build
  idf.py -p PORT flash monitor

Replace PORT with the correct serial port.

LVGL dependency
---------------
ESP-IDF Component Manager downloads LVGL 9 from the component registry.
An internet connection may be required for the first build. The LVGL source
is not copied into the framework ZIP.

You can select a different board and display profile with CMake options.
See ../../documentation/technical/kct_lvgl_system.md for full instructions.

Build mode
----------
Debug is the default. To select Release:

  idf.py -DKCT_BUILD_TYPE=release build

# End of file.
