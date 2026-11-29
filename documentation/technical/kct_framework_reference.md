<!--
File: documentation/technical/kct_framework_reference.md

Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.

License: GPL-3.0-or-later
-->

# Framework reference

This guide helps you find the right part of the KCT ESP-IDF Framework.
If you have not yet built a project, begin with
[Getting started](../getting_started.md).

## Find the feature you need

| What you want | Where to look |
| --- | --- |
| Choose the correct hardware | [Device configuration](kct_device_configuration.md) |
| Build and load an application | [Build configuration](kct_build_configuration.md) |
| Write your first application | [Application quick start](kct_application_quick_start.md) |
| Understand public functions | [Application API](kct_application_api.md) |
| Identify the chip and wireless support | [Microcontroller information](kct_esp_microcontrollers.md) |
| Combine display, touch and SD-card features | [Device session](kct_device_session.md) |
| Read and write files | [Storage controllers](kct_storage_controllers.md) |
| Draw buttons and other widgets | [LVGL 9 graphics](kct_lvgl_system.md) |
| Plan controlled joint movement | [Motion control](kct_motion_control.md) |

See the [test applications](../../userland_test_applications/readme.md)
for working examples. Each project explains its hardware needs and build
commands in `readme_build.txt`.

## When you need more detail

- [GPIO pin types](kct_gpio_types.md) explains pin numbers and the value
  used for an unconnected pin.
- [Memory use](kct_memory_optimisation.md) explains drawing buffers and
  checking free memory.
- [Memory and configuration ownership](kct_structure_memory.md) explains
  which configuration values must remain valid while a controller runs.

## Use hardware safely

A hardware profile describes intended connections, but cannot verify
wiring or electrical safety. Use the board's documentation when connecting
peripherals. Motor applications need independent physical protection;
storage applications should close files and unmount devices before removal.
<!-- End of file. -->
