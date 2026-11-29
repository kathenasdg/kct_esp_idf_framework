<!--
File: documentation/readme.md

Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.

License: GPL-3.0-or-later
-->

# Documentation

New to the framework? Begin with [Getting started](getting_started.md).
It explains how to build, load and run your first application.

The [test applications guide](../userland_test_applications/readme.md)
shows which projects are available and what hardware each one needs.

## Guides by task

| What you want to do | Guide |
| --- | --- |
| Build a project or change Debug/Release settings | [Build configuration](technical/kct_build_configuration.md) |
| Choose a board, display or touch profile | [Device configuration](technical/kct_device_configuration.md) |
| Write a small application | [Application quick start](technical/kct_application_quick_start.md) |
| Understand the available functions | [Application API](technical/kct_application_api.md) |
| Use display, touch and storage together | [Device session](technical/kct_device_session.md) |
| Use a microSD card, USB drive or flash settings | [Storage](technical/kct_storage_controllers.md) |
| Make buttons, sliders and other screen graphics | [LVGL 9 graphics](technical/kct_lvgl_system.md) |
| Plan arm, leg or other joint movements | [Motion control](technical/kct_motion_control.md) |
| Measure display and firmware memory | [Memory optimisation](technical/kct_memory_optimisation.md) |
| Understand host-side validation | [Host test guide](../framework_tests/host_mock/host_mock_readme.md) |
| Check chip capabilities, Wi-Fi and Bluetooth | [Microcontroller information](technical/kct_esp_microcontrollers.md) |

## More detailed references

The following guides are useful when you need to investigate hardware,
memory usage or how the framework manages configuration data:

- [GPIO pin types](technical/kct_gpio_types.md): valid pin values and
  unconnected pins.
- [Memory use](technical/kct_memory_optimisation.md): drawing buffers,
  free memory and measuring usage.
- [Memory and configuration ownership](technical/kct_structure_memory.md):
  which settings and objects an application must keep alive.
- [Framework reference](technical/kct_framework_reference.md): where to find
  the main application features.

You do not need to read every guide before trying a simple application.

## Helping the development effort

Please consider donating to the developer via the image link below.

[![Buy Me A Coffee](buy_me_a_coffee.png)](https://buymeacoffee.com/kathenasorg)

<!-- End of file. -->
