#
# File: readme_build.txt
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
#

KCT DISPLAY, TOUCH AND SD CARD CONTROLLER TEST - BUILD OPTIONS
==================================================

Purpose
-------
One call initialises the YAML-selected display and touch, including the owned
touch I2C bus. The storage component mounts the YAML-selected SD card on a
separate SPI bus. The application draws red, green and blue horizontal bands
across the full screen using the selected display dimensions.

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

Minimal application setup
-------------------------

The application uses profile-based touch and display initialisation.
It does not repeat the hardware settings from the selected YAML in main.c.
The framework creates and owns the touch I2C bus, initialises the touch and
LCD drivers, clears the panel and turns on the configured backlight.

Choose matching display and MCU-board profiles, for example:

    idf.py -DKCT_DEVICE_CONFIGURATION_DEVICE=guition_jc4827w543c \
        -DKCT_MCU_CONTROLLER_BOARDS_DEVICE=guition_jc4827w543c build

The generic profile does not provide wired hardware and the example
will report ESP_ERR_NOT_SUPPORTED instead of inventing GPIO assignments.

For hardware outside the YAML schema (for example an RGB panel requiring
custom timing values), use the original explicit configuration API.

SD card operation
-----------------

Insert a FAT32-formatted microSD card before starting the example.
The example mounts the card on SPI3, writes /sdcard/hello.txt, reads the
file back to the serial monitor and unmounts it. The display uses SPI2.
If the card is absent or cannot be mounted, touch and display remain usable.

The MCU-board profile supplies SD CS, CMD/MOSI, CLK and DAT0/MISO.
The default board profile is generic.
Use KCT_MCU_CONTROLLER_BOARDS_DEVICE to select a wired board.
No filesystem is automatically formatted or erased on mount failure.

# End of file.
