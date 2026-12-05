<!--
File: getting_started.md

Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.

License: GPL-3.0-or-later
-->

# Getting started

This guide takes you from a downloaded framework to a running test on an ESP32 board. Start with
the microcontroller detection test; it does not need a screen, touch controller or storage card
and move on from there.

## 1. Prepare your computer and board

You need:

- A compatible ESP32 board and a suitable data-capable USB cable.
- ESP-IDF installed and set up for your operating system.
- The KCT framework unpacked into a folder on your computer.

ESP-IDF is Espressif's toolkit for building and loading programs. Follow its
[installation instructions](https://docs.espressif.com/projects/esp-idf/) if you have not set it up
yet. Open a terminal with the ESP-IDF environment active before using `idf.py`.

Requires ESP-IDF v6.1.1

`Note:` Use your terminal of choice on MacOS, GNU Linux or WSL for Windows. For GNU Linux I suggest
using Fedora, Red Hat Enterprise Linux or AlmaLinux. I do not support Debian or any of its
derivatives.

## 2. Pick a test application

Each folder under `userland_test_applications/` is a separate project. All 14 projects include a
`readme_build.txt` describing what they need and how to build them.

`Hint:` If you are using a displa with MCU, I would start with
`userland_test_applications/lvgl_colorworks` and after that
`userland_test_applications/lvgl_gui_overkill`. Your third choice is all on you.

If you are using an MCU board with no display, I would suggest the
`microcontroller_detection_test` followed by the `mcu_controller_board_test`. Your third choice is
all you.

## 3. Build the project

From the framework's top-level folder, run:

```sh
cd userland_test_applications/lvgl_colorworks
idf.py set-target esp32s3
idf.py build
```

`esp32s3` is an example target for an ESP32-S3 chip. **Use the target that matches your board.**
`idf.py build` compiles the application and its required framework components. Debug is the initial
build mode; use `idf.py -DKCT_BUILD_TYPE=release build` to request a separate, performance-optimised
Release configuration. An existing build directory remembers its selected mode.

For display, touch and storage projects, you may also need to select hardware profiles. A profile is
a saved description of the expected board, wiring and attached hardware. Follow that project's
`readme_build.txt` rather than assuming its defaults match your board. See
[device configuration](technical/kct_device_configuration.md) when you need to change a profile.

## 4. Transfer the application and see its messages

Connect the board to your computer, then run:

```sh
idf.py -p PORT flash
```

to  flash the device and to reset and monitor output on the serial console, below.

```sh
idf.py -p PORT monitor
```

Replace `PORT` with the serial port used by your board. For example, port names differ between
macOS, Windows and Linux.

## 5. Try another project

Choose another application from the
[test applications guide](../userland_test_applications/readme.md). Read its hardware requirements
before building or connecting accessories. Some projects need a touch display, a storage device or
additional setup.

## If something goes wrong

| Problem | What to check first |
| --- | --- |
| `idf.py` cannot be found | Open an ESP-IDF terminal and confirm installation |
| Wrong chip target | Check the board model and rerun `idf.py set-target` |
| No serial port or output | Check the data cable, connection and chosen port |
| Display or touch does not work | Check wiring and the selected hardware profiles |
| Build reports a missing dependency | Check ESP-IDF setup and the project's build instructions |
| Debug optimisation error | Correct both application and bootloader Debug (`-Og`) options in `sdkconfig`, or back it up and regenerate it |
| LVGL reports insufficient stack | Follow the application's `readme_build.txt` |
| SD card or USB drive is not found | Check the board's supported connection and storage format |

Some USB Host projects need a separate connection for serial messages. Follow the instructions in
the project before changing USB wiring.

## Staying safe

Use spare storage media when testing: some projects write or replace `hello.txt`. Before enabling
motors, verify the hardware and install an independent physical emergency stop. A valid software
configuration alone cannot make wiring or mechanical movement safe.

To go further, read the [documentation index](readme.md) or the
[application quick start](technical/kct_application_quick_start.md).

<!-- End of file. -->
