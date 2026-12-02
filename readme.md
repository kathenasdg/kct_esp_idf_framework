<!--
File: readme.md

Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.

License: GPL-3.0-or-later
-->

# KCT ESP-IDF Framework

Current version: 2026.11.144.0

## What is the framework?

The KCT ESP-IDF Framework helps you make applications for supported ESP32
boards without having to write all the hardware setup code yourself.
It provides reusable software for displays, touch screens, SD-card and USB
storage, I2S audio, motor controllers, robotic movement and LVGL 9 graphics.
Build-time YAML profiles describe supported board connections.

The framework works with **ESP-IDF**, [Espressif](https://www.espressif.com)
tools for building and running ESP32 applications. You can start with a supplied
test application, then adapt it to your own project. No previous experience with
every hardware controller is needed, but you must use a board and wiring the
framework supports.

## Developer

Phil Wyett is approachable, but if you have an issue with this framework,
please file a bug in the issue tracker.

Emails are answered, but be patient and eventually you shall recieve a reply.

`Note:` Emails replies can take a week, months or even years if you have no
manners or are demanding, in the belief that I am here to serve you and fix
all of your problems.

## Getting started

If this is your first time using the framework, follow the
[getting started guide](documentation/getting_started.md). It covers the
software you need, choosing a test application, building it, and running it
on a compatible board.

The quickest first test is **microcontroller detection**, which prints
information about the ESP32 without requiring a display or SD card. The
framework currently includes 14 separate example applications.

## Choose what you want to do

| I want to... | Start here |
| --- | --- |
| Build and run a project | [Getting started](documentation/getting_started.md) |
| Try a screen, touch controls or other hardware | [Test applications](userland_test_applications/readme.md) |
| Select my board and its connected devices | [Hardware configuration](documentation/technical/kct_device_configuration.md) |
| Make a touchscreen interface | [LVGL 9 graphics](documentation/technical/kct_lvgl_system.md) |
| Read or write files | [Storage](documentation/technical/kct_storage_controllers.md) |
| Plan robotic joint movement | [Motion control](documentation/technical/kct_motion_control.md) |
| Test speaker output | [Display and audio example](userland_test_applications/display_and_audio_controller_test/readme_build.txt) |
| Test the framework without hardware | [Host regression tests](framework_tests/host_mock/host_mock_readme.md) |
| Write my own application | [Application quick start](documentation/technical/kct_application_quick_start.md) |

## Building and running

Each project in `userland_test_applications/` has its own
`readme_build.txt` with the hardware requirements and build commands.
Most projects can be built with `idf.py build`, then sent to the board with
`idf.py -p PORT flash monitor`. Replace `PORT` with your board's serial port.

Some projects require specific board profiles or additional components.
Read their instructions *before* building. Debug and Release use separate
configuration files (`sdkconfig` and `sdkconfig.release`). Release requires
`-O2` optimisation for both application and bootloader. See
[build configuration](documentation/technical/kct_build_configuration.md).

## Hardware and safety

A selected hardware profile describes the expected connections; it does not
identify the board connected to your computer. Check the actual board,
power supply, pin assignments and connected devices before running a test.

- Display and touch tests need compatible hardware and the correct profiles.
- Storage tests can overwrite a file named `hello.txt`; use spare media.
- Motor and motion demonstrations are not substitutes for physical safety
  equipment or an emergency-stop circuit.
- A screen-based STOP button is a graphics demonstration, **not** a device
  emergency stop.

## Find more help

The [documentation index](documentation/readme.md) lists the existing user
guides, from basic setup to detailed API information. The framework is under
active development: public interfaces may change, and host tests do not
replace a target build or a safety check on real hardware.

## Helping the development effort

Please consider donating to the developer via the image link below.

[![Buy Me A Coffee](buy_me_a_coffee.png)](https://buymeacoffee.com/kathenasorg)

## Affiliate

For quality hardware for your project, please consider using WAVESHARE, I do.

[![WAVESHARE](waveshare.png)](https://www.waveshare.com/)

<!-- End of file. -->
