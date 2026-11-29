#
# File: userland_test_applications/sdcard_test/readme_build.txt
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
#

KCT SD CARD TEST - BUILD OPTIONS
================================

Purpose
-------
Mount the microSD card defined by the MCU-board YAML, write hello.txt,
read it back and print the contents to the serial monitor.

Insert a FAT32-formatted microSD card before building and flashing.

Build commands
--------------
From this example directory with ESP-IDF activated:

  idf.py set-target esp32s3
  idf.py -DKCT_MCU_CONTROLLER_BOARDS_DEVICE=guition_jc4827w543c build
  idf.py -p PORT flash monitor

The example defaults to the Guition MCU-board profile unless you explicitly
select a different profile. Profiles with unknown SD pins cannot mount a card.

The Guition MCU-board YAML explicitly selects SPI3 for SD storage to
avoid the display's SPI2 bus. For another board, set
storage.sd_card_spi_host to spi2, spi3 or none as wired. There is no
automatic card formatting or deletion. Check the SD MOSI/MISO connections
against your exact hardware revision if mounting fails.

Build modes
-----------
Debug is the default. Use -DKCT_BUILD_TYPE=release for Release builds.
See ../../documentation/technical/kct_build_configuration.md.

# End of file.
