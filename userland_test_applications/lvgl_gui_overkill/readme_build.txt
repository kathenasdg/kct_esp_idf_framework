#
# File: readme_build.txt
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
#

LVGL GUI OVERKILL - BUILD OPTIONS
================================

Purpose
-------
An interactive LVGL 9 demonstration with three tabs, buttons, a progress
bar, slider, dropdown menu, switch, roller, dial, checkboxes, radio-style
choices and a scrollable list. It includes an always-visible DRAW FPS counter.

The counter measures completed LVGL refresh cycles that actually drew
pixels. It does not measure the application loop rate or the LCD's hardware
refresh rate. An idle screen can show 0 FPS, which is normal.

Hardware
--------
Both profiles default to generic. Select matching hardware explicitly.
The demonstration requires a configured touch screen but no SD card.
All actions are simulated: START and STOP do not control real equipment.

Main task stack
---------------
LVGL draws in app_main. The application requests a 24576-byte stack in
sdkconfig.defaults and checks the active setting during CMake setup.
An existing sdkconfig can override the default. If configuration fails,
use idf.py menuconfig, then ESP System Settings > Main task stack size,
and set at least 24576 bytes. Repeat for Release if necessary.
The application prints a stack high-water reading after startup.

Build commands
--------------
Activate ESP-IDF 6.1 and run these commands from this directory:

  idf.py set-target esp32s3
  idf.py -DKCT_DEVICE_CONFIGURATION_DEVICE=guition_jc4827w543c \
      -DKCT_MCU_CONTROLLER_BOARDS_DEVICE=guition_jc4827w543c build
  idf.py -p PORT flash monitor

Replace PORT with the serial port for your board.

Debug is the default. To select Release:

  idf.py -DKCT_BUILD_TYPE=release build

Dependency
----------
ESP-IDF Component Manager provides LVGL 9. The first build may require
internet access. See ../../documentation/technical/kct_lvgl_system.md.

Using the demonstration
-----------------------
LIVE: start or stop the animated progress bar, or use the slider manually.
CONTROLS: change the accent, toggle animation, change speed or use the dial.
INPUTS: try checkboxes, mutually exclusive radio choices and scrolling.
The frame counter stays visible above the tabs. Scroll vertically inside
each page. Drawing may be slower on QSPI than a framebuffer-backed display.

# End of file.
