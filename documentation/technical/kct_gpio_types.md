<!--
File: documentation/technical/kct_gpio_types.md

Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.

License: GPL-3.0-or-later
-->

# GPIO type conventions

The framework uses ESP-IDF `gpio_num_t` for physical General Purpose
Input/Output (GPIO) pins in public structures, driver configuration,
function parameters, hardware validation and generated configuration
objects.

## Type and sentinel values

Include `driver/gpio.h` when declaring a GPIO field or parameter. Use
`gpio_num_t` for an actual ESP pin number, including optional or unconnected
signals. Use `GPIO_NUM_NC` to mean that no pin is connected. Check a pin
before using it to drive a signal or build a bit mask.

An I²C slave address is **not** a GPIO number. Bus APIs use `uint8_t` for
seven-bit addresses; device configuration uses `int8_t` when `-1` must
represent an unconfigured address. Display geometry, touch coordinates,
logical header pin indices, signal levels, frequencies and other quantities
likewise retain their purpose-specific types.

## Device profiles and YAML generation

YAML pin assignments remain human-readable integers, with `-1` for an absent
connection. The native, host-compiled YAML readers use ordinary `int` values
to parse and validate that source text without depending on the target ESP-IDF
headers. The generated C assigns these validated values directly to `gpio_num_t`
fields without explicit casts; runtime validators also use `gpio_num_t`.

The MCU controller-board mapping and the display/touch profile use the same
GPIO field type. Applications can therefore copy a generated pin directly
into a display configuration or an ESP-IDF bus configuration without narrowing
it first.

## Application checks

Use `gpio_num_t` consistently for GPIO fields, callbacks and parameters.
Do not assume that it occupies one byte; its size depends on the target
toolchain. Rebuild the application and its components together whenever
public structure layouts change.

A GPIO type does not establish electrical suitability. Check the chosen
chip, selected YAML profile, pin capabilities and physical wiring before
using a signal. `GPIO_NUM_NC` still means that no connection is assigned.

<!-- End of file. -->
