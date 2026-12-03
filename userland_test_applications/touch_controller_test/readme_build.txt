#
# File: readme_build.txt
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
#

KCT TOUCH CONTROLLER TEST - BUILD OPTIONS
==========================================

Purpose
-------
Reads touch positions using the selected display-device profile. The
framework sets up the touch controller and its I2C bus, so the application
does not need to configure the bus directly. Unsupported touch controllers
may need a separate driver.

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

# End of file.
