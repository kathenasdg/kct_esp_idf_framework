#
# File: userland_test_applications/mcu_controller_board_test/readme_build.txt
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
#

KCT MCU CONTROLLER BOARD TEST - BUILD OPTIONS
==============================================

Purpose
-------
Checks the selected MCU-board profile against the detected ESP32 chip and
prints basic capability information. This check cannot confirm the board
manufacturer or whether its physical pins match the selected profile.

Build commands
--------------
From this example directory, with ESP-IDF activated:

  idf.py set-target esp32s3
  idf.py build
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

# End of file.
