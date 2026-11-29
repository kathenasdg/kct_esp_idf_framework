#
# File: userland_test_applications/usb_storage_test/readme_build.txt
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
#

KCT USB STORAGE TEST - BUILD OPTIONS
================================

Purpose
-------
Detect a USB Mass Storage Class flash drive, mount its FAT filesystem,
write hello.txt, read it back and print the result on a serial console.

The framework handles USB insertion and removal automatically on one
connected mass-storage drive. Nothing is formatted automatically.

Hardware prerequisites
----------------------
The ESP32-S2/S3/P4 must have a genuine USB HOST/OTG connector with D+/D-
connected correctly and a protected +5 V VBUS source capable of powering
the attached drive. An ESP chip supporting USB does NOT prove its board
connector can power a USB flash drive. Verify the circuit diagram first.

On ESP32-S3, the USB-Serial-JTAG interface and OTG peripheral may share
the same USB PHY. Use a separate UART console for output when host mode
makes USB serial monitoring unavailable. The Guition JC4827W543C's USB
host VBUS wiring has not been verified for this example.

Build commands
--------------
From userland_test_applications/usb_storage_test with ESP-IDF 6.1 activated:

  idf.py set-target esp32s3
  idf.py build
  idf.py -p PORT flash monitor

On the first build, the ESP-IDF Component Manager downloads Espressif's
usb_host_msc component and its dependencies from the registry.

Insert a FAT16/FAT32 USB drive and wait for the serial output. Never
remove a drive during an active write. For hardware validation use a
spare test drive, as hello.txt is deliberately overwritten.

Build modes
-----------
Debug is the default. Use -DKCT_BUILD_TYPE=release for Release builds.
See ../../documentation/technical/kct_build_configuration.md.

# End of file.
