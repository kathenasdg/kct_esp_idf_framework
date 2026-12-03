#
# File: readme_build.txt
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
#

KCT DISPLAY CONTROLLER TEST - BUILD OPTIONS
============================================

Purpose
-------
The YAML profile supplies the display model, transport, rotation and GPIO.
The example initialises the panel, queries its logical dimensions, draws
three horizontal bands (red, green and blue) across the screen and then
enters its application loop.

Build commands
--------------
From this example directory, with ESP-IDF activated:

  idf.py set-target esp32s3
  idf.py -DKCT_DEVICE_CONFIGURATION_DEVICE=guition_jc4827w543c \
      -DKCT_MCU_CONTROLLER_BOARDS_DEVICE=guition_jc4827w543c build
  idf.py -p PORT flash monitor

The target and device YAML must match the hardware. For details of the shared
application API see ../../documentation/technical/kct_application_api.md.

Build modes
-----------
Debug is the default. To build with Release settings, run:

  idf.py -DKCT_BUILD_TYPE=release build

To select Debug again, run:

  idf.py -DKCT_BUILD_TYPE=debug build

The chosen mode is saved in the build folder. For separate Debug and
Release output, see ../../documentation/technical/kct_build_configuration.md.

Profile-based initialisation
----------------------------

main.c uses kct_display_controllers_initialize_from_build_profile().
The framework translates the selected YAML into controller, bus and GPIO
settings, clears the display and enables its backlight when configured.

The lower-level kct_display_controllers_initialize() API remains available
for custom startup tables and RGB panels requiring extra timing settings.

# End of file.
