<!--
File: documentation/technical/kct_structure_memory.md

Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.

License: GPL-3.0-or-later
-->

# Memory layout and configuration ownership

The framework avoids keeping unnecessary copies of hardware configuration.
Some configuration records are shared by components instead of being copied
into each controller. This guide explains what your application must keep
available while it uses those components.

## Optional RGB display configuration

A display using RGB wiring needs a separate configuration record. A software
SPI or QSPI display does not need one.

```c
static const kct_display_controllers_rgb_configuration panel_rgb = {
    // Add the full pin and timing settings for your own display.
    .pixel_clock_hertz = 12000000u,
    .framebuffer_in_psram = true
};

kct_display_controllers_configuration display_configuration = {0};
display_configuration.rgb = &panel_rgb;
```

This is an example of passing a configuration record, **not** a complete
working display profile. Use the correct settings for your board.

The display controller reads this record during initialisation. The record
must stay valid and unchanged until initialisation finishes. Using a static,
read-only record is recommended for board profiles.

## Reading board pin configuration

The board's `profile` member points to firmware configuration generated from
the selected YAML file. The framework owns that configuration. Your
application must not free or modify it.

Use the typed board GPIO functions where possible. Advanced applications can
inspect `board.profile->pin_mapping` or
`board.profile->fixed_gpio_numbers` when needed.

## Optional companion microcontroller information

A controller-board object keeps information about the main microcontroller.
If your application also needs details of a companion controller, supply
storage that remains available while the board object is in use:

```c
kct_mcu_controller_boards board = {0};
kct_esp_microcontrollers_device_snapshot companion = {0};

esp_err_t result = kct_mcu_controller_boards_initialize_with_companion_storage(
    &board,
    &companion);
```

The application owns `companion`. The framework neither allocates nor frees
it. Alternatively, call `kct_esp_microcontrollers_detect()` to request a
complete microcontroller snapshot when needed.

## Correct object ownership in new applications

- Supply an RGB configuration record separately and set
  `display_configuration.rgb` to point to it. It must stay valid through
  display initialisation.
- Read board wiring through `board.profile->pin_mapping` and
  `board.profile->fixed_gpio_numbers`; these are generated, read-only data.
- Access the primary chip information through
  `touch_display_controller.primary_microcontroller`.
- Provide caller-owned companion snapshot storage only if the application
  needs that additional information to outlive a detection call.
- Rebuild all application objects when a public structure layout changes.
  Do not mix object files compiled against different framework versions.

For practical memory measurement and buffer sizing, see the
[memory optimisation guide](kct_memory_optimisation.md).

<!-- End of file. -->
