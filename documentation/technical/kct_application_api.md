<!--
File: kct_application_api.md

Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.

License: GPL-3.0-or-later
-->

# KCT application API conventions

The framework uses the same development pattern throughout its examples:
**choose the correct profile or configuration, initialise once, then run your
application loop**. Initialise a caller-owned object to zero before use.

## Standard operations

| Purpose | Naming | Behaviour |
| --- | --- | --- |
| Start an instance | `..._initialize()` | Validate and acquire its resources |
| Start from YAML | `..._initialize_from_build_profile()` | Use the build-selected immutable configuration |
| Release an instance | `..._deinitialize()` | Release owned resources and allow safe reuse |
| Change an output | `..._set_...()` | Explicitly perform a hardware state change |
| Inspect information | `..._get_...()` | Return configuration or metadata through caller-owned storage |
| Read live hardware | `..._read_...()` | Query a peripheral, potentially with I/O errors |

Touch-only profile instances use `kct_touch_controllers_profile_initialize()`,
`kct_touch_controllers_profile_get_points()` and
`kct_touch_controllers_profile_deinitialize()`. Keeping these functions under
`profile_` makes bus ownership explicit, while existing low-level APIs continue
to borrow an application-owned I²C registration. The integrated touch/display
component has its own equivalent profile-based one-call setup.

The microcontroller detection service is stateless: call
`kct_esp_microcontrollers_detect()` when a snapshot is needed. There is no
artificial initialisation handle or deinitialisation requirement.

## Naming new functions

Use the full component prefix, followed by an optional hardware subsystem,
then a descriptive operation and object. Put implementation qualifiers such
as `_locked` last. Apply the same convention to new private helpers.
Use lowercase snake_case for functions and types, and uppercase snake_case
for macros. Initialisation variants should describe the additional resource
or configuration, as in
`kct_motion_control_initialize_with_queue_capacity()`.

## Checking Wi-Fi and Bluetooth

The MCU-board YAML profile has separate settings for Wi-Fi, Bluetooth
Classic and BLE. The board-aware functions return configured support and
live driver state independently:

- `kct_mcu_controller_boards_check_wifi()`
- `kct_mcu_controller_boards_check_bluetooth_classic()`
- `kct_mcu_controller_boards_check_bluetooth_ble()`

These checks do not connect, advertise or start a radio. See
[kct_esp_microcontrollers.md](kct_esp_microcontrollers.md) for an example.

## Checking ESP-NOW

`kct_mcu_controller_boards_inspect_esp_now()` reports both the configured
board capability and the current local ESP-NOW readiness. The board capability
comes from `wireless.esp_now` in the selected MCU-board YAML profile. The
lower-level `kct_esp_microcontrollers_inspect_esp_now()` returns a compact
state, driver error and peer count.
Neither call starts a radio or sends a message. See
[kct_esp_microcontrollers.md](kct_esp_microcontrollers.md) for an example.

## Build-selected hardware

The display, touch and MCU-board examples obtain their configuration from the
selected YAML profiles. An application does not have to duplicate GPIO
assignments, panel dimensions or the touch I²C bus configuration.

```c
kct_touch_display_controller device = {0};

ESP_ERROR_CHECK(kct_touch_display_controller_initialize_from_build_profile(
    &device));

while(true) {
    // Your application code goes here.
    vTaskDelay(pdMS_TO_TICKS(100u));
}
```

A touch-only example similarly uses:

```c
kct_touch_controllers_profile_device touch = {0};

ESP_ERROR_CHECK(kct_touch_controllers_profile_initialize(&touch));

while(true) {
    // Read touch events and run the application.
    vTaskDelay(pdMS_TO_TICKS(100u));
}
```

Call the matching deinitialiser when stopping an application or switching
hardware. Profile-owned I²C handles cannot be shared with other components.
For a combined panel, use `kct_touch_display_controller` instead of creating
separate owners of the same I²C port.

## Motor and CNC safety

Motor drivers and CNC shields are **not** described by the current device YAML
schema. The framework must not invent electrical connections for them.

Use `kct_motor_driver_get_default_configuration()` or
`kct_cnc_shield_get_default_configuration()` to obtain safe defaults. Both leave
all physical GPIOs unassigned (`GPIO_NUM_NC`). Assign pins from the relevant
board and driver documentation before calling `initialize()`.

An initialised stepper driver or CNC shield remains disabled until the
application explicitly enables it. External emergency stop, current limiting,
power isolation and motion limits remain application/hardware responsibilities.
The examples do not generate a motor step pulse or apply non-zero PWM.

## Read-only configuration access

`kct_motor_driver_get_configuration()`,
`kct_cnc_shield_get_configuration()`, and
`kct_mcu_controller_boards_get_configuration()` return borrowed, immutable
views. No configuration copy or heap allocation is made for these queries.
These pointers are valid only while the instance remains initialised.

`kct_display_controllers_get_dimensions()` and
`kct_touch_display_controller_get_dimensions()` return the active logical
resolution after rotation using two caller-owned `uint16_t` variables.

## Memory and ownership

- The lower-level component APIs allow specialised wiring and drivers.
- The one-call touch profile stores two I²C handles only when that interface is
  used.
- All example state is caller-owned; no additional persistent singleton or
  dynamic configuration allocation is introduced.
- Board GPIO maps continue to reference generated, read-only profile data.
- Microcontroller companion details remain optional caller-owned storage.

## Example projects

The [test applications](../../userland_test_applications/readme.md) show
how to use the public interfaces. Each application has a `readme_build.txt`
with build commands and hardware requirements. For a simple starting point,
see [application quick start](kct_application_quick_start.md).

Display, touch and MCU-board projects use selected YAML profiles. Motor and
CNC projects require verified, explicitly assigned hardware pins.

## Storage

The storage component follows the same simple lifecycle:

`kct_storage_controllers_initialize()` loads the selected MCU-board YAML
pin mapping.

`kct_storage_controllers_set()` writes a text file, and
`kct_storage_controllers_get()` reads it.

`kct_storage_controllers_deinitialize()` unmounts the FAT filesystem and
owned SPI bus.

See [storage configuration](kct_storage_controllers.md) for examples and
safeguards.

## Display configuration validation

The standalone display and combined touch/display components both use
`kct_display_controllers_validate_configuration()` to check supported
controllers, bus wiring, GPIO assignments, panel dimensions, rotation and
startup commands. This removes separate controller eligibility lists.

Manual RGB configurations still need complete panel timing and pin data.
The automatic YAML path does not invent missing RGB wiring or timings.
The Waveshare ESP32-S3-Touch-LCD-4B has a dedicated, verified wiring
profile and a separate typed constructor for its ST7701S RGB timing and
startup commands. The generic one-call display/session API deliberately
rejects that board because three serial-control pins reside on a shared
TCA9554 expander, not on ESP32 GPIOs.

## Waveshare ESP32-S3-Touch-LCD-4B

Select `waveshare_esp32_s3_touch_lcd_4b` for both the display and MCU-board
profiles. A single application-owned I2C bus on GPIO47/GPIO48 serves the
TCA9554 expander (`0x20`), GT911 (`0x14`), and ES8311 codec (`0x18`).

Initialise one `kct_io_expanders_tca9554` object and share that *same*
object with these typed APIs:

- `kct_display_controllers_waveshare_4b_initialize()` starts the ST7701S
  RGB565 480x480 display and its active-low backlight on GPIO4.
- `kct_touch_controllers_profile_initialize_with_expander()` resets GT911
  through EXIO5/EXIO6, then borrows the existing I2C bus.
- `kct_audio_controllers_es8311_initialize_from_build_profile()` starts
  48 kHz, 16-bit mono I2S playback with I2C codec control. The speaker
  amplifier remains off until startup succeeds, then uses EXIO3.

The display startup serial pins are EXIO0 (CS), EXIO2 (clock), and EXIO1
(data), *not* MCU GPIO0/GPIO2/GPIO1. The expander uses serialized
read-modify-write transactions so the display and amplifier cannot erase
one another's output settings. Display and audio borrow the expander;
all three clients borrow the I2C bus. Shut down audio, touch and display
before deinitialising the expander and finally deleting the bus.

The board-specific ES8311 API supports playback only. Its ES7210
microphone ADC is not initialized. Unsupported wiring, sample format,
codec selection or an uninitialised expander returns an error rather than
falling back to a different bus or default profile. See the dedicated
[Waveshare 4B guide](kct_waveshare_esp32_s3_touch_lcd_4b.md).

## Hardware four-pin SPI displays

An ST7796S display can use the ESP-IDF SPI master instead of software-driven
SPI. In the display's YAML profile set `display.interface: SPI4`, enter the
verified clock, MOSI, chip-select and data/command GPIOs, and set
`display.qspi_clock_hz` to a supported frequency. That field is used by
both hardware SPI and QSPI.

`SPI` selects the software-driven bus. `QSPI` is different: it uses
four **data** pins and is required by the JC4827W543C's NV3041A display.
Do not change that board's profile to `SPI4`.

For a manually configured ST7796S display, select
`KCT_DISPLAY_CONTROLLERS_BUS_HARDWARE_SPI`. Supply the same four GPIOs,
`qspi_clock_frequency_hertz` (1–40 MHz), and `qspi_host` (1 for SPI2, 2 for
SPI3).
Use a speed confirmed by the display maker and by hardware testing.

The display owns the selected SPI bus until deinitialisation finishes.
Choose a different host if an SD-card or other component already owns it.

## Optional reusable QSPI DMA buffer

By default, QSPI display initialisation tries to reserve two DMA buffers,
each up to 8,192 bytes, for pipelined pixel transfers. If the pair cannot
be allocated, individual transfers use a bounded temporary buffer instead.
An application can choose the synchronous, caller-buffer path by lending
a 512-byte buffer through
`kct_display_controllers_set_qspi_scratch_buffer()`.

The borrowed memory must have at least 512 bytes, be DMA-capable and be
correctly aligned for SPI DMA. It remains owned by the application and must
remain valid until the application clears the setting or deinitialises the
display. Never share it between displays operating concurrently.

Passing `NULL` restores automatic selection: the persistent two-buffer path
when available, otherwise bounded temporary allocation. The borrowed
path uses synchronous transfers; the fast path queues DMA chunks but still
finishes before the drawing call returns. Measure throughput, internal free
memory and the largest DMA allocation on the target device.

## Direct parallel RGB framebuffer access

ST7701S and ST7262 RGB displays require a native, driver-owned RGB565
framebuffer. LVGL automatically uses it in direct mode and ignores the
partial-buffer row count. It is not an optional fallback mechanism.
Custom renderers can also borrow it via these three public APIs:

- `kct_display_controllers_rgb_acquire_framebuffer()` returns the native
  base pointer and byte count under an exclusive rendering lease.
- `kct_display_controllers_rgb_flush_framebuffer()` publishes an inclusive
  dirty rectangle using the same base pointer, without copying pixels.
- `kct_display_controllers_rgb_release_framebuffer()` ends the lease.
  Never free the pointer or keep using it after release.

The lease rejects competing ordinary draw, rotation and panel teardown
operations. The caller must serialize framebuffer writes and flushes,
use physical row stride (width times two bytes), and release the lease
before shutting down the panel. LVGL performs these operations for its
users; do not separately acquire the framebuffer while LVGL is attached.
The single framebuffer can tear during continuous scanout.
See [direct RGB release notes](kct_direct_rgb_release_2026_11_152_0.md).

## SD-card read error reporting

The SD-card text reader tests `ferror()` immediately after the initial read
before attempting to detect overflow. It only reads an additional byte when
its output buffer was filled, avoiding stream operations after a read error.
The file is always closed, and errors leave the output as an empty string.

## YAML device session (optional)

For a display, touch and optional SD card on a known board, include
`kct_device_session.h`, declare `kct_device_session device = {0};` and call
`kct_device_session_initialize(&device, true);` once. Read touch data through
`kct_device_session_get_touch_points()` in the normal application loop.

The session records optional card errors separately from display startup.
Close all SD-card streams before calling
`kct_device_session_deinitialize()`. See
[device session guide](kct_device_session.md) for ownership and error details.

## Optional touch and CNC improvements

For touch panels that give several noisy readings, use
`kct_touch_controllers_get_filtered_event()` with a caller-owned filter state.
Set `stable_sample_count` to 1 for immediate events, or a higher number to
confirm a press or release. Set a small `minimum_movement_pixels` value to
ignore tiny changes. Existing touch APIs keep their original behaviour.

For small XY CNC moves, use `kct_cnc_motion_run_line_xy()` after choosing
both directions and arming the motors. It spreads integer steps between the
axes and uses a gradual speed ramp. This loop still relies on software time.
For more accurate single-axis STEP pulse widths, use
`kct_cnc_motion_run_hardware_steps()`, which uses the ESP32 RMT peripheral.
Both methods check end stops, but neither replaces an independent physical
emergency-stop circuit or real-world motor safety tests.

## Hardware-assisted multi-axis CNC movement

The explicit `kct_cnc_motion_run_hardware_line()` API moves two to four independent axes
with synchronized RMT transmit channels. Pass four signed step counts (X, Y, Z, A),
using zero for unused axes, and starting/running whole pulse periods in microseconds.
Select matching directions and arm the interlock first. The symmetric ramp is specified
in coordination ticks. A request must contain at least two moving axes; the existing
single-axis and software XY functions remain available.

Each coordination tick checks all moving axes before submitting a single symbol to each
channel. An idle axis sends an all-low symbol so all channels start together. Integer
line stepping determines which axes receive pulses. The owner waits for completion and
checks end stops again before another tick. There is no queued multi-step pulse train.
RMT hardware determines pulse widths; task scheduling and driver overhead may lengthen
actual periods. The API is blocking, but does not busy-wait for pulse delays.

Targets without hardware RMT TX synchronization return an error. Availability also
depends on free RMT channels in the same group. Errors latch the motion fault and disable
motor outputs. Do not automatically replay a failed move using software; the position
may have changed. Re-home before another move. If RMT teardown fails, live driver memory
is retained and the interlock rejects rearming, fault clearing and deinitialization until
reboot. This is intentional to avoid releasing memory or GPIOs still owned by hardware.

One task must exclusively own all shield and motion API calls. The API does not support
concurrent software cancellation. A physical emergency stop must independently remove
motor power. Validate pulse timing, limit-switch behavior and stopping distance on the
actual hardware before use. Hardware sync does not guarantee a particular throughput.

<!-- End of file. -->
