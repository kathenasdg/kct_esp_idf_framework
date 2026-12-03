<!--
File: kct_device_configuration.md

Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.

License: GPL-3.0-or-later
-->

# KCT device configuration

The framework uses **hardware profiles** to describe your ESP32 board,
display and touch controller. You choose these profiles when building an
application, so your program does not have to repeat every pin number.
Profiles are simple YAML text files. The build converts the selected files
into read-only C configuration data for your application.

This guide explains how to choose and edit profiles, check that they
match your hardware, and use the configuration functions when needed.
For your first project, see [Getting started](../getting_started.md).

## Contents

- [Concepts and boundaries](#concepts-and-boundaries)
- [Where to find profiles](#where-to-find-profiles)
- [Selecting profiles](#selecting-profiles)
- [How configuration becomes firmware
  data](#how-configuration-becomes-firmware-data)
- [YAML format and rules](#yaml-format-and-rules)
- [Display and touch YAML schema](#display-and-touch-yaml-schema)
- [Microcontroller-board YAML schema](#microcontroller-board-yaml-schema)
- [Supplied profiles](#supplied-profiles)
- [Public API](#public-api)
- [Capability information](#capability-information)
- [Validation and compatibility](#validation-and-compatibility)
- [Using configuration in application
  code](#using-configuration-in-application-code)
- [Adding or changing a profile](#adding-or-changing-a-profile)
- [Testing and troubleshooting](#testing-and-troubleshooting)
- [Limitations and safety](#limitations-and-safety)

For hardware discovery, memory, companion processors and runtime board
verification,
see the companion [ESP microcontroller detection and hardware verification
guide](kct_esp_microcontrollers.md).

## Concepts and boundaries

**A profile** is a named description of known hardware, such as its identity,
controller chips, interfaces and General-Purpose Input/Output (GPIO) wiring.
**YAML** is a human-readable text format used to keep this information outside
C source code. **CMake** is the build system that selects and processes the
files. **ESP-IDF** is Espressif's software development framework for ESP
microcontrollers.

The two independent selections are:

| Profile | Describes | Selection setting |
| --- | --- | --- |
| Display/controller-board profile | Display identity, panel driver, screen size, display GPIO wiring, optional touch controller and touch bus | `KCT_DEVICE_CONFIGURATION_DEVICE` |
| Microcontroller-board profile | Board identity, chip/module, logical header pins, peripheral pins and dedicated onboard connections | `KCT_MCU_CONTROLLER_BOARDS_DEVICE` |

The term *display-controller-board profile* refers to the display/touch device
description; its `device.integrated_controller` field says whether that device
incorporates its main microcontroller. This is different from the separately
selected *microcontroller-board profile*.

The selected YAML files are **not** read by the firmware. Native tools parse
them during the build and write C source files. Those sources are compiled
into the application and expose immutable configuration objects with static
lifetime. There is no application-side YAML loader, no profile switching after
compilation, and no automatic selection of the physical board.

The system separates three questions:

1. **Can the YAML be parsed and generated?** The host-side generators enforce
   their schemas and basic bus wiring requirements.
2. **Is the resulting profile usable and compatible?** Public validation
   functions check runtime-facing conditions and relationships between the
   two profiles.
3. **Does the actual hardware work?** Display, touch and board components must
   initialise their hardware and applications must verify the physical
   connections. A valid profile is not an electrical test.

A successful build therefore does not imply that either profile passes the
runtime validation API or that a connected device has been recognised.

## Where to find profiles

The supplied hardware profiles are inside
`components/kct_device_configuration/devices/`:

- `display_controllers/` contains display and touch profiles.
- `mcu_controller_boards/` contains microcontroller-board profiles.

The component's `include/` folder contains public C headers for applications.
Do not edit files generated inside a build directory; change the source YAML
profile and rebuild instead.

## Selecting profiles

Both the default display selection and the default microcontroller-board
selection are `generic`.

From an ESP-IDF example or application directory, `idf.py build` uses these
defaults in a fresh build. Generic profiles do not declare usable hardware
wiring. To select a Guition display while leaving the MCU board unspecified,
use the CMake cache settings with `idf.py`:

```sh
idf.py -DKCT_DEVICE_CONFIGURATION_DEVICE=guition_jc4827w543c \
       -DKCT_MCU_CONTROLLER_BOARDS_DEVICE=generic build
```

For a separate microcontroller board, select its YAML profile explicitly:

```sh
idf.py -DKCT_DEVICE_CONFIGURATION_DEVICE=generic \
       -DKCT_MCU_CONTROLLER_BOARDS_DEVICE=keyestudio_esp32_s3_pro build
```

The settings may be changed independently, but an integrated display device
cannot be paired with a different named MCU-controller-board profile. To
declare the actual Guition board, set both selectors to `guition_jc4827w543c`:

```sh
idf.py -DKCT_DEVICE_CONFIGURATION_DEVICE=guition_jc4827w543c \
       -DKCT_MCU_CONTROLLER_BOARDS_DEVICE=guition_jc4827w543c build
```

If the board is not identified, `generic` is a neutral selection, not an
automatic board-detection mode. A stale CMake cache can retain a previous
named choice: supply both selectors or run `idf.py fullclean` and configure
again. A project can also set the selectors as CMake cache values before the
component is configured. The component checks that both selected `<name>.yaml`
files exist and stops CMake configuration if either is missing. It does not
silently choose a different file. Reconfigure or rebuild after changing the
selection so that the generated C source matches it.

If the build host's compiler is not discovered, set
`KCT_DEVICE_CONFIGURATION_HOST_CC` to an appropriate native C compiler. The
component searches for `cc`, `gcc` or `clang` and requires a compiler capable
of compiling the generators as GNU C17. This is a **host** compiler, separate
from the ESP-IDF cross-compiler that builds the firmware.

> Selection and compatibility are separate matters. When the display YAML
declares `device.integrated_controller: 1`, CMake rejects a different named
board selection before firmware compilation. The runtime
`kct_device_configuration_validate_profiles()` check remains available for
dynamically constructed profile pairs and GPIO conflicts. The `generic`
MCU-board selection is accepted at configuration time but deliberately
reports `INCOMPLETE` in the full runtime validator because its pin mapping
is unknown.

## How configuration becomes firmware data

```text
CMake selections
    |-- display YAML ----------------> display/touch generator ---+
    |                                                              |
    +-- microcontroller-board YAML -> MCU-board generator ---------+
                                                                   |
                                          generated, typed .c files
                                                                   |
                                                  ESP-IDF compiler
                                                                   |
                                                firmware image
                                                                   |
                                public accessors / validation functions
```

The build turns the selected YAML files into C data that your application
can read through the public configuration functions. The generated files
are kept in the build directory. They are recreated when needed, so edit the
YAML profiles rather than their generated output.

The generated configuration stays read-only while the application is running.
It does not use heap memory for loading YAML on the device.

## YAML format and rules

The included reader deliberately implements a **small subset of YAML**, not
the entire language. Use the supplied profile files as templates.

- Top-level mapping sections end with a colon, such as `device:`, `display:`,
  `touch:`, `notes:`, `pins:` or `fixed_gpio:`. Fields are indented beneath
  their section.
- Values are plain scalar text, decimal integers or, for the
  microcontroller-board digital/analogue headers, fixed-size bracketed
  comma-separated integer lists.
- Blank lines and comments are accepted. A `#` outside quotes starts a comment
  when it occurs at the beginning of the line or after whitespace.
- A scalar may have matching single or double quotes; a quoted empty string
  (`""`) is used for unknown descriptive fields. This reader is not a complete
  YAML escaping or nested-data implementation.
- Unknown keys, repeated keys, malformed entries, missing mandatory fields,
  invalid numbers and overlong lines cause generation to fail. The reader
  reports the YAML filename and line for malformed entries.
- All numeric values are decimal, including I²C addresses. Enter an I²C
  address such as `93` for `0x5D`; do not use hexadecimal YAML syntax.
- A GPIO value of `-1` means **unassigned or undocumented**. It does not
  identify a GPIO that can be used safely.
- Integer flags use `0` for false and `1` for true, rather than
  `true`/`false` strings.

The shared reader has a 1,024-byte line buffer. The display generator uses
up to 512-byte text fields and the microcontroller-board generator uses up
to 160-byte text fields; values must fit with their terminating character.
Avoid complex YAML features such as nested maps, anchors, block strings or
arbitrary lists.

### Display and touch YAML schema

Display/touch YAML lives in `devices/display_controllers/`. Every named key
in the following groups is required, **except** `display.data2_gpio`,
`display.data3_gpio` and `display.qspi_clock_hz`, which are optional for
older or non-QSPI inputs but become necessary for a fully wired QSPI
configuration.

| YAML key | Meaning and constraints |
| --- | --- |
| `device.id` | Unique device identifier; must be recognised by the display generator's `device_model_enum()` mapping |
| `device.name` | Non-empty descriptive name |
| `device.manufacturer` | Manufacturer or an empty string |
| `device.model` | Product model or descriptive label |
| `device.revision` | Hardware revision or an empty string |
| `device.chip` | `ESP32-S3` or `any` |
| `device.module` | Chip/module identification, or an empty string |
| `device.integrated_controller` | `1` if the display device contains the main microcontroller, otherwise `0` |
| `display.controller` | Display chip name, or `unknown` for an incomplete template |
| `display.interface` | `SPI` (software), `SPI4` (hardware four-pin display SPI), or `QSPI` |
| `display.width`, `display.height` | Panel dimensions in pixels; generator accepts 0–4096, while a usable runtime profile requires non-zero dimensions |
| `display.rotation` | Initial rotation in degrees: `0`, `90`, `180` or `270`; the driver may support fewer rotations |
| `display.chip_select_gpio` | Display chip-select connection |
| `display.clock_gpio` | Display clock connection |
| `display.data_out_gpio` | SPI MOSI / QSPI D0 |
| `display.data_in_gpio` | SPI MISO / QSPI D1 |
| `display.data2_gpio`, `display.data3_gpio` | QSPI D2 and D3; optional schema keys, required on a complete QSPI bus |
| `display.data_command_gpio` | SPI data/command pin; must be `-1` for complete QSPI profiles using inline commands |
| `display.qspi_clock_hz` | Hardware SPI or QSPI clock in hertz; `SPI4` and QSPI require 1,000,000–40,000,000 |
| `display.reset_gpio` | Optional panel reset pin, or `-1` |
| `display.backlight_gpio` | Optional display backlight control pin, or `-1` |
| `display.backlight_active_level` | Level which enables the backlight, `0` or `1` |
| `display.color_inversion_enabled` | Requested initial colour inversion, `0` or `1` |
| `display.gpio_mapping_complete` | `1` only when the display wiring is supplied and intended for runtime use |
| `touch.controller` | Touch chip name, or `unknown` when no runtime touch is configured |
| `touch.technology` | Descriptive sensing technology (for example `capacitive`) |
| `touch.interface` | Bus name; active touch currently requires `I2C` |
| `touch.selection` | `none`, `automatic`, `gt911`, `ft6336u`, `cst816s`, `cst9220`, `generic` or `unsupported` |
| `touch.i2c_address` | Seven-bit address as a decimal number (0–127), or `-1` when unconfigured |
| `touch.i2c_sda_gpio`, `touch.i2c_scl_gpio` | I²C data and clock pins; required for active touch |
| `touch.reset_gpio`, `touch.interrupt_gpio` | Optional touch reset and interrupt pins, or `-1` |
| `touch.i2c_clock_khz` | Touch bus speed in kilohertz (0–1000); non-zero for active touch |
| `touch.runtime_supported` | `1` only when the supplied touch connection should be used at runtime |
| `notes.summary` | Human-readable notes and hardware cautions |

All display/touch GPIO fields must be `-1` or 0–63 at generation time. A
complete display map requires non-negative, distinct bus pins and must not
reuse a bus pin for display reset or backlight. QSPI additionally requires
all four data lines, an allowed controller, a sufficiently high QSPI clock
and no separate data/command GPIO. A complete SPI map requires the data/command
GPIO. An incomplete/generic mapping may deliberately leave values unset.

The generator reads the YAML I²C address into a host-side `int` and validates
its range before generating a narrower `int8_t` configuration field. The
fixed-address capability table also uses `int8_t` so `-1` remains available for
controllers without a fixed address. Actual I²C bus APIs use `uint8_t` after
validation. Grouping the one-byte configuration fields reduces structure
padding without packed structures; as these generated profile objects are
immutable, the saving is primarily in firmware read-only storage rather than
heap memory.

The generator checks an active touch profile against the touch capability
table: known controller, supported selection, `I2C` interface, permitted
seven-bit address, data and clock GPIOs, and a non-zero clock rate. It emits
`touch_i2c_clock_frequency_hertz` by multiplying the YAML kilohertz value by
1,000.

The generated `display_driver_supported` field is **calculated**, not entered
in YAML. It is set using `kct_device_configuration_display_profile_is_ready()`
and therefore reflects the stricter *profile-ready* capability mask, not merely
the presence of a driver implementation.

### Microcontroller-board YAML schema

Microcontroller-board YAML lives in `devices/mcu_controller_boards/`.
**All fields listed below are required**, including entries whose value is `-1`.

| YAML key | Meaning and constraints |
| --- | --- |
| `device.id` | Board identifier; must equal `device.profile` |
| `device.name` | Readable board name |
| `device.manufacturer` | Manufacturer or empty string |
| `device.model` | Board model string |
| `device.revision` | Hardware revision or empty string |
| `device.chip` | `ESP32-S3` or `any`; named board profiles require `ESP32-S3` |
| `device.module` | Module designation or empty string |
| `device.profile` | `generic`, `espduino_s3`, `keyestudio_esp32_s3_pro` or `guition_jc4827w543c` |
| `pins.digital` | Exactly 14 integer GPIO entries, representing logical `D0` to `D13` |
| `pins.analog` | Exactly 6 integer GPIO entries, representing logical `A0` to `A5` |
| `pins.i2c_sda`, `pins.i2c_scl` | Optional I²C bus connections |
| `pins.spi_cs`, `pins.spi_sck`, `pins.spi_mosi`, `pins.spi_miso` | Optional SPI connections |
| `pins.uart_tx`, `pins.uart_rx` | Optional serial transmit/receive connections |
| `pins.onboard_led` | Optional onboard LED connection |
| `fixed_gpio.rgb_led_data` | Dedicated addressable RGB LED data connection |
| `fixed_gpio.current_sense_output` | Current-sense output |
| `storage.sd_card_spi_host` | SD-card controller: `none`, `spi2` or `spi3` |
| `fixed_gpio.sd_card_chip_select` | Memory-card chip-select / DAT3 |
| `fixed_gpio.sd_card_command` | Memory-card command / MOSI |
| `fixed_gpio.sd_card_clock` | Memory-card clock |
| `fixed_gpio.sd_card_data_zero` | Memory-card DAT0 / MISO |
| `fixed_gpio.usb_data_plus`, `fixed_gpio.usb_data_minus` | USB data connections |

The `storage.sd_card_spi_host` value is required and is independent of the
SPI pins. A board without SD storage uses `none` and four unassigned SD pins.
A declared SPI2 or SPI3 SD-card host requires all four SD GPIOs. The runtime
checks that the selected chip provides that controller before allocating it.

All values in the `pins` and `fixed_gpio` sections must be decimal `-1` or 0–63.
The array counts are fixed by `KCT_MCU_CONTROLLER_BOARDS_DIGITAL_PIN_COUNT` (14)
and `KCT_MCU_CONTROLLER_BOARDS_ANALOG_PIN_COUNT` (6). Logical `D0` and `A0`
labels are **header positions**, not physical GPIO numbers. Duplicate
assignments may be deliberate aliases in an MCU-board profile, and MCU-board
validation range-checks them rather than demanding uniqueness.

The `fixed_gpio` fields describe dedicated onboard hardware connections. They
are different from freely chosen external header functions and are used during
combined-profile conflict checks. Do not guess or fill in undocumented board
wiring.

### MCU-board memory requirements

Every board YAML includes an explicit `requirements` section:

```yaml
requirements:
  minimum_flash_bytes: 0
  minimum_accessible_psram_bytes: 0
```

These values are non-negative byte counts. Zero disables the corresponding
resource check. The generator requires both entries and emits them into the
immutable C profile. Runtime board verification compares the configured flash
minimum against physically measured flash, and the PSRAM minimum against the
external RAM actually exposed by the ESP-IDF allocator. Missing measurements
are reported as incomplete, not as a confirmed mismatch. The Guition profile
uses a conservative usable-PSRAM threshold rather than treating the nominal
module capacity as fully available heap memory.

The shared public GPIO helper
`kct_device_configuration_gpio_is_valid_for_chip()`
validates declarative pin ranges, while the live microcontroller service checks
the actual ESP-IDF target's GPIO capabilities. See the hardware verification
guide for details.

## Supplied profiles

| Family | Profile | Recorded information and readiness |
| --- | --- | --- |
| Display/touch | `generic` | Unwired template with unknown controllers, zero panel dimensions and runtime support disabled; not ready for display or touch initialisation |
| Display/touch | `guition_jc4827w543c` | Integrated ESP32-S3, NV3041A 480 × 272 QSPI display and GT911 I²C touch; includes declared GPIOs and default hardware settings |
| Microcontroller board | `generic` | Descriptive template; all pin assignments are `-1`; the shared MCU-board validator deliberately returns `INCOMPLETE` |
| Microcontroller board | `espduino_s3` | ESP32-S3 identity recorded, but header and peripheral GPIO assignments remain unverified and unassigned |
| Microcontroller board | `keyestudio_esp32_s3_pro` | ESP32-S3 KS5034 identity and documented fixed LED, current-sense, memory-card and USB connections; logical header mapping remains unassigned |
| Microcontroller board | `guition_jc4827w543c` | Matching integrated ESP32-S3-WROOM-1-N4R8 profile; GT911 I²C on GPIO8/GPIO4; documented GT911, microSD, USB and UART pins, while unknown external header and dedicated LED pins remain unassigned |

The GUITION profile declares display CS/clock/D0/D1/D2/D3 on
GPIO45/47/21/48/40/39, an active-high backlight on GPIO1, and GT911
SDA/SCL/reset/interrupt on GPIO8/4/38/3. It specifies a QSPI clock of
20,000,000 Hz and a seven-bit touch address of 93 (`0x5D`). Its YAML notes
warn that GPIO45 is a strapping pin and that the actual hardware revision
must be checked.

The Keyestudio profile records its onboard RGB LED on GPIO45, current sense
on GPIO1, memory-card connections on GPIO39/35/37/36 and USB data on GPIO20/19.
The `espduino_s3` profile does **not** claim verified pin assignments. The
supplied information is descriptive and should always be checked against the
exact board revision and schematic.

## Public API

All headers in `components/kct_device_configuration/include/` are public.
The principal entry point is:

```c
#include "kct_device_configuration.h"
```

That header includes the display/touch profile type, the MCU-board type and
the capability declarations. Callers needing only one family may include its
specific header instead.

### Public header reference

| Header | Public contents |
| --- | --- |
| `kct_device_configuration.h` | Unified identity and active-profile types, validation status enumeration, profile access, identity helpers and validators |
| `kct_device_configuration_display_controllers.h` | `kct_device_configuration_profile`, display device model and touch selection enumerations, display profile accessors |
| `kct_device_configuration_mcu_controller_boards.h` | `kct_device_configuration_mcu_controller_boards_build_configuration`, board models, logical pin mapping, fixed-pin IDs, board accessor and chip comparison |
| `kct_device_configuration_capabilities.h` | Display/touch capability types, interface flags and capability lookups |
| `kct_device_configuration_display_controller_boards_build_config.h` | Display generated-object type alias and `extern` declaration |

### Active profiles and identity types

`kct_device_configuration_active_profiles` holds `const` pointers named
`display` and `mcu_board`. Its two targets are independently generated.
`kct_device_configuration_identity` is a small common view of `device_id`,
`device_name`, `manufacturer`, `model_name`, `hardware_revision`,
`microcontroller_chip` and `microcontroller_module`.

Display profiles use the field name `model_name`; MCU-board profiles store
their descriptive model under `device_model`. The identity accessor normalises
this difference. Identity strings are **borrowed from the generated objects**.
Do not modify or free them.

| Function | Purpose and result |
| --- | --- |
| `kct_device_configuration_get_profiles(void)` | Returns a non-null pointer to the static pair of active profiles |
| `kct_device_configuration_get_display_identity(void)` | Returns the display identity by value, with borrowed strings |
| `kct_device_configuration_get_mcu_board_identity(void)` | Returns the board identity by value, with borrowed strings |
| `kct_device_configuration_get_display_controller_boards_build_profile(void)` | Returns a `const kct_device_configuration_profile *` to the display data |
| `kct_device_configuration_get_mcu_controller_boards_build_profile(void)` | Returns a `const kct_device_configuration_mcu_controller_boards_build_configuration *` to the board data |
| `kct_device_configuration_chip_is_compatible(configured_chip, detected_chip)` | Returns `true` for an exact chip-name match or a configured `any` with a **non-empty** detected chip name; rejects missing names |

The public `kct_device_configuration_profile` structure contains identity
strings, display type and interface, panel dimensions and rotation, GPIOs,
QSPI clock, backlight level/inversion, capability/readiness indicators, touch
controller/selection, touch I²C metadata, integrated-controller flag and notes.
Its display and touch GPIO members use ESP-IDF `gpio_num_t`; unset pins use
`GPIO_NUM_NC` (represented by `-1` in YAML).

The public MCU-board configuration structure contains identity fields, a
`kct_mcu_controller_boards_model`, a `kct_mcu_controller_boards_pin_mapping`,
and a `fixed_gpio_numbers[]` array. The pin mapping contains the 14 digital
and 6 analogue GPIOs plus I²C, SPI, UART and LED connections, using ESP-IDF
`gpio_num_t` values. The fixed-pin array indexes follow
`kct_mcu_controller_boards_fixed_gpio` (RGB LED, current sense, four
memory-card signals and USB D+/D−).

The public display model enumeration distinguishes
`KCT_DEVICE_CONFIGURATION_MODEL_GENERIC` and
`KCT_DEVICE_CONFIGURATION_MODEL_GUITION_JC4827W543C`. The MCU-board model
enumeration distinguishes `KCT_MCU_CONTROLLER_BOARDS_MODEL_GENERIC`,
`KCT_MCU_CONTROLLER_BOARDS_MODEL_ESPDUINO_S3`,
`KCT_MCU_CONTROLLER_BOARDS_MODEL_KEYESTUDIO_ESP32_S3_PRO` and
`KCT_MCU_CONTROLLER_BOARDS_MODEL_GUITION_JC4827W543C`. These describe profile
families, not hardware detection results.

The touch selection enumeration includes `AUTOMATIC`, `GT911`, `GENERIC`,
`NONE`, `UNSUPPORTED`, `FT6336U`, `CST816S` and `CST9220`, each with the
`KCT_DEVICE_CONFIGURATION_TOUCH_SELECTION_` prefix. The choice is compiled
from the YAML `touch.selection` field.

### Validation API

All validators return `kct_device_configuration_validation_status`, not a
boolean. They report the **first** failure found:

| Function | What it checks |
| --- | --- |
| `kct_device_configuration_validate_display_profile(profile, detected_chip)` | Display identity, required wiring, supported controller/interface, geometry, chip requirement, GPIO validity/uniqueness, and active touch configuration |
| `kct_device_configuration_validate_mcu_board_profile(profile, detected_chip)` | Board identity and enumerated model agreement, chip requirement, GPIO ranges and generic-board incompleteness |
| `kct_device_configuration_validate_profiles(profiles, detected_chip)` | Both profiles together: integrated-board identity, chip agreement, individual validity and collisions with dedicated board connections |
| `kct_device_configuration_validation_message(status)` | Returns the static, human-readable description of a status, with a fallback for unrecognised values |

`detected_chip` may be `NULL` to skip comparison against a detected chip.
Supplying an actual name enables chip compatibility checking. These functions
do not discover the chip themselves.

| Status | Meaning |
| --- | --- |
| `KCT_DEVICE_CONFIGURATION_VALID` | All checks performed by that validator passed |
| `KCT_DEVICE_CONFIGURATION_INCOMPLETE` | Required information is absent, the selected profile is intentionally generic, or the declared configuration is not ready |
| `KCT_DEVICE_CONFIGURATION_UNSUPPORTED_CONTROLLER` | Controller or touch selection is not recognised/supported in that context |
| `KCT_DEVICE_CONFIGURATION_UNSUPPORTED_INTERFACE` | Declared controller and bus combination cannot be represented or used as required |
| `KCT_DEVICE_CONFIGURATION_INVALID_GPIO` | A necessary GPIO is missing or its number is invalid |
| `KCT_DEVICE_CONFIGURATION_CONFLICTING_GPIO` | A GPIO has been assigned to disallowed overlapping connections |
| `KCT_DEVICE_CONFIGURATION_INCOMPATIBLE_CHIP` | A declared or detected microcontroller chip is incompatible |
| `KCT_DEVICE_CONFIGURATION_PROFILE_CONFLICT` | The separate device identities or board models contradict one another |
| `KCT_DEVICE_CONFIGURATION_INVALID_ARGUMENT` | A required input profile/pointer is `NULL` |

`VALID` means the declared profile passed these **software checks**, not that
a display or sensor was successfully initialised.

## Capability information

The public capability API uses three separate masks for a display controller:

- `driver_interfaces`: bus types implemented by the driver.
- `yaml_profile_interfaces`: bus types the current YAML schema can describe.
- `ready_profile_interfaces`: bus types for which the existing profile supplies
  enough information to attempt profile-driven initialisation.

The interface bits are `KCT_DEVICE_CONFIGURATION_INTERFACE_SPI` (`1u`),
`KCT_DEVICE_CONFIGURATION_INTERFACE_QSPI` (`2u`) and
`KCT_DEVICE_CONFIGURATION_INTERFACE_RGB` (`4u`). `SPI4` uses the existing
SPI bit, but is supported only by ST7796S. These are **bit flags**, not
sequential interface IDs. Lookup names are case-sensitive.

| Display controller | Driver interfaces | YAML interfaces | Ready-profile interfaces |
| --- | --- | --- | --- |
| `NV3041A` | SPI, QSPI | SPI, QSPI | QSPI |
| `ILI6485` | SPI | SPI | None |
| `ST7701S` | RGB | None | None |
| `ST7796S` | SPI, SPI4 | SPI, SPI4 | SPI, SPI4 |
| `ST7262` | RGB | None | None |
| `CO5300` | QSPI | QSPI | None |

An RGB driver can exist without a corresponding YAML-described, ready-to-start
panel: RGB timing and extra pin details are not currently represented by this
configuration schema.

| Function in `kct_device_configuration_capabilities.h` | Purpose |
| --- | --- |
| `kct_device_configuration_find_display_capability(name)` | Returns a borrowed capability-table entry or `NULL` |
| `kct_device_configuration_interface_bit(interface_name)` | Converts `SPI`, `SPI4`, `QSPI` or `RGB` to a flag; otherwise returns zero |
| `kct_device_configuration_display_supports_interface(controller, interface)` | Checks driver-level support |
| `kct_device_configuration_display_yaml_supports_interface(controller, interface)` | Checks whether the YAML profile schema can describe the pair |
| `kct_device_configuration_display_profile_is_ready(controller, interface)` | Checks the stricter, profile-ready mask |
| `kct_device_configuration_find_touch_capability(name)` | Returns a borrowed touch capability entry or `NULL` |
| `kct_device_configuration_touch_address_is_valid(controller, address)` | Checks a seven-bit touch I²C address against the controller table |
| `kct_device_configuration_touch_selection_matches(selection, controller)` | Checks a named or automatic YAML selection against a controller name |

The touch capability table contains `GT911` (`gt911`), `FT6336U` (`ft6336u`),
`CST816S` (`cst816s`), `CST9220` (`cst9220`) and `GENERIC` (`generic`). FT6336U
uses address `0x38`, CST816S uses `0x15`, and CST9220 uses `0x5A`. GT911 accepts
`0x5D` or `0x14`, depending on its reset/address-selection sequence; `GENERIC`
has no single fixed address in the table. All addresses must lie between 0 and
127. The configuration capability function treats `automatic` as matching
**GT911 or FT6336U only**, not arbitrary touch controllers.

## Validation and compatibility

The build-host generators and the firmware-facing validators have
**different responsibilities**. Generation enforces schema membership and
basic values. Runtime validation can reject a profile which was deliberately
generated as incomplete or which conflicts with another selected profile.

### Display and touch checks

`kct_device_configuration_validate_display_profile()` checks, in order, that
a profile pointer and core identity/controller values exist, that an optional
detected chip matches, that display mapping is marked complete, and that a
known controller supports the YAML-described interface. It also requires the
generated `display_driver_supported` flag, non-zero panel dimensions and a
rotation of 0, 90, 180 or 270 degrees.

For SPI, chip select, clock, data-out and data/command pins are required.
For `SPI4`, four display pins are required: clock, MOSI, chip select
and data/command (D/C). MISO is not needed for write-only ST7796S drawing.
The ESP-IDF SPI master drives the clock and data lines. The display owns
SPI2 or SPI3 while initialised; do not assign an already-owned SPI host.
An existing `SPI` profile remains software-driven.

For QSPI, chip select, clock and all four data pins are required; a non-zero
QSPI clock is also required. Required connections, optional display reset and
optional backlight must not reuse a GPIO in this validation. When
`touch_runtime_supported` is set, the function also checks the declared
selection/controller, I²C bus, address, non-zero clock, SDA/SCL pins and
optional touch reset/interrupt pins. Active display and touch GPIOs must
not collide.

A GPIO of `-1` is accepted for genuinely optional connections, but not
required bus pins. Numbers outside 0–63 are rejected. For profiles whose
`microcontroller_chip` is exactly `ESP32-S3`, validation restricts the
range to 0–48 and rejects GPIO22–GPIO25. These are profile-level range
checks; other chip-specific and electrical restrictions must still be
checked against hardware documentation.

### Microcontroller-board checks

`kct_device_configuration_validate_mcu_board_profile()` requires a non-empty
board identifier and chip requirement, optionally compares the detected chip,
checks known board model/identifier combinations and range-checks all declared
header, peripheral and fixed GPIO entries. It permits repeated board pin
aliases. For a `GENERIC` board model it deliberately returns `INCOMPLETE`
even when all numeric ranges are valid, because its pinout is not verified.

### Combined-profile checks

`kct_device_configuration_validate_profiles()` first rejects missing pointers.
If a non-generic display profile declares an integrated main controller,
combining it with a **different named MCU-board** is a profile conflict.
Two non-`any` chip requirements must also agree. The function then validates
the display and board separately. If both are valid, it checks display GPIO
assignments against the board's declared fixed-purpose connections. It does
not reserve logical `D0`/`A0` header aliases, configure the GPIO peripheral
or inspect actual electrical wiring. This combined fixed-connection comparison
examines display pins, not every touch pin.

When the MCU-board profile is explicitly set to generic, a combined validation call
can return `INCOMPLETE` even when the independently selected display profile
is ready. Validate the appropriate individual profile when the other half of
the hardware is deliberately unspecified.

## Using configuration in application code

Add `kct_device_configuration` as an ESP-IDF component requirement in your
application's `main/CMakeLists.txt` when using the public API directly:

```cmake
idf_component_register(
    SRCS "main.c"
    INCLUDE_DIRS "."
    REQUIRES kct_device_configuration
)
```

A minimal example prints both selected profile identities and validates the
display. `NULL` deliberately skips live chip comparison; pass a detected chip
string if the application has already obtained one through the microcontroller
component.

```c
#include <stdio.h>
#include "kct_device_configuration.h"

void app_main(void)
{
    const kct_device_configuration_active_profiles *profiles =
        kct_device_configuration_get_profiles();
    const kct_device_configuration_identity display =
        kct_device_configuration_get_display_identity();
    const kct_device_configuration_identity board =
        kct_device_configuration_get_mcu_board_identity();

    printf("Display profile: %s (%s)\n", display.device_name,
        display.device_id);
    printf("MCU-board profile: %s (%s)\n", board.device_name, board.device_id);

    const kct_device_configuration_validation_status result =
        kct_device_configuration_validate_display_profile(profiles->display,
            NULL);
    printf("Display configuration: %s\n",
           kct_device_configuration_validation_message(result));

    if(result != KCT_DEVICE_CONFIGURATION_VALID) {
        // Do not attempt display initialisation with this profile.
        return;
    }

    // Continue with the appropriate display-controller component.
}
```

Use the returned profile's GPIO values only with the correct hardware driver
and only after checking readiness. The separate `kct_mcu_controller_boards`
component supplies runtime board initialisation and logical/fixed pin lookup,
while `kct_display_controllers`, `kct_touch_controllers` and
`kct_touch_display_controller` consume the relevant display and touch data.
Configuration access does **not** itself create I²C/SPI buses, reserve pins
or initialise devices.

The framework includes runnable examples under
`userland_test_applications/display_controller_test/`,
`userland_test_applications/touch_controller_test/`,
`userland_test_applications/display_touch_and_sdcard_controller_test/`
and `userland_test_applications/mcu_controller_board_test/`.
Their `readme_build.txt` files explain the profile selection used by each test.

## Adding or changing a profile

1. **Identify the exact hardware.** Obtain the schematic,
   display/touch-controller data sheets, pin assignments, voltage
   requirements and board revision. Preserve unknown connections as `-1`.
2. **Copy an appropriate YAML file.** Place it in `devices/display_controllers/`
   or `devices/mcu_controller_boards/`, using a meaningful filename and a
   matching identity/profile identifier. Keep every required key even when its
   value is empty or unassigned.
3. **Check schema and capability support.** A new display device identifier
   must be added to `kct_device_configuration_device_model` and to the display
   generator's `device_model_enum()`. A new board family must be added to
   `kct_mcu_controller_boards_model`, the MCU generator's allowed profile names
   and enum emission, and the runtime board model/identity validation as
   applicable. A new controller or interface may additionally require
   capability table and driver support changes.
4. **Expose the selector.** Add the new name to the appropriate CMake cache
   `STRINGS` choices and update the unknown-profile diagnostic text. Ensure
   the selected YAML path exists.
5. **Generate and validate.** Check syntax, distinct bus pins and
   special-purpose pins. Add relevant positive and negative generator,
   validator, driver and host-mock tests. For new schema keys, update the
   descriptor table, storage, required-field mask, public type and source
   emission together.
6. **Build and test on hardware.** Run an ESP-IDF build for the target and
   verify actual reset, bus operation, panel output, touch orientation and
   board pin connections. Treat profile-readiness flags as software guidance,
   not certification.

Changing a GPIO assignment in a YAML file does not change the connected
circuitry. For integrated boards, take care not to choose a contradictory
second board profile; the combined validator deliberately checks this
relationship.

## Testing and troubleshooting

From the framework root, run the host-side regression suite with Zsh and a
native C compiler:

```sh
zsh framework_tests/host_mock/test_mock_run.zsh
CC=gcc zsh framework_tests/host_mock/test_mock_run.zsh
```

The unified configuration test compiles the real generators and their shared
parser, generates display/MCU configurations and exercises the public
accessors, capabilities and validators. It runs without ESP-IDF target
hardware. Other host tests cover display, touch, motor and CNC behaviour.
These checks cannot prove target linking, peripheral timing or electrical
compatibility.

For an ESP-IDF installation and a supported target, the build matrix script
exercises the declared profile/example combinations:

```sh
zsh framework_tests/build_all_configurations.zsh
```

This script requires `idf.py` and builds the included examples across the
named display and MCU-board choices. For faster diagnosis, build a single
example and profile combination first.

| Symptom | Likely cause or next check |
| --- | --- |
| CMake reports an unknown profile | Check the selector spelling and confirm that `<selection>.yaml` exists in the correct directory |
| CMake cannot find a native compiler | Install `cc`, `gcc` or `clang`, or set `KCT_DEVICE_CONFIGURATION_HOST_CC` |
| Generator says a YAML field is unknown or repeated | Compare its section/key against the appropriate schema and remove duplicates |
| Generator reports an incomplete configuration | Retain all required fields, including placeholders and the fixed-length pin lists |
| Generator rejects a GPIO or bus | Check decimal ranges, `-1` assignments, bus type, QSPI requirements and duplicate display GPIOs |
| Generator says the device ID or profile is unknown | Update the supported model/profile mapping and public enum; adding a YAML file alone is not enough |
| Validator reports `INCOMPLETE` | Inspect profile readiness, missing wiring, non-zero dimensions and the deliberately generic board behaviour |
| Validator reports `PROFILE_CONFLICT` | Check integrated display identity against the selected board and recognised board model |
| Validator reports `INCOMPATIBLE_CHIP` | Compare `device.chip` in both profiles and the detected chip name, if supplied |
| Validator reports `CONFLICTING_GPIO` | Check display/touch pin reuse and dedicated fixed-function board connections |
| Firmware builds but hardware does not respond | Verify target, PCB revision, power, controller model, reset sequence, bus pins and driver-specific requirements |

## Limitations and safety

- The system is **compile-time configuration**, not automatic board recognition
  or a runtime hardware abstraction that reserves GPIOs.
- The public validators are **software checks**. They do not prove that a
  declared GPIO is electrically safe, that a bus is physically connected, or
  that a driver supports every panel variant and rotation.
- The generic profiles intentionally retain missing data; they should not be
  treated as fully wired devices.
- Current generator chip labels are limited to `ESP32-S3` and `any`, even though
  the wider framework may contain support for other ESP chips. Do not extend
  this without implementing and testing the corresponding schema and validation
  changes.
- A controller may have a driver but **not** a YAML-ready profile. Consult the
  three separate capability masks before trying to initialise hardware.
- The YAML reader is intentionally restricted and should not be used as a
  general-purpose YAML library.
- Board header pin aliases are not automatically reserved. Combined validation
  compares active display pins with fixed-purpose board signals, an explicitly
  assigned onboard LED and independent UART signals; intentional shared
  peripheral connections still require application-level ownership.
- Touch-controller selection and configuration do not guarantee probe success.
  The correct physical address, reset sequence, interrupt wiring and I²C speed
  must be verified on the device.
- The actual application remains responsible for peripheral ownership, hardware
  startup and safe shutdown. The runtime MCU-board report uses declared minimum
  flash and accessible-PSRAM sizes and never treats a chip-model match as
  verified board identity.

For the public declarations, consult the headers under
`components/kct_device_configuration/include/`. For exact parser and validation
behaviour, the corresponding `tools/` and `src/` implementations remain
authoritative.

## Runtime board-profile storage

Generated board profiles remain immutable compiled data. The runtime
`kct_mcu_controller_boards` object stores a pointer to its generated profile
rather than copying its GPIO arrays. The public `board.profile` field provides
access to the mapping when needed; typed GPIO lookup functions remain the
preferred interface. See [kct_structure_memory.md](kct_structure_memory.md)
for examples, migration steps and snapshot ownership.

## Writing applications from selected profiles

See [Application quick start](kct_application_quick_start.md) for minimal
YAML-driven display and touch/display examples. These initialisers provide
the required hardware setup from the selected build profile while leaving
the explicit configuration APIs available for specialised applications.

## Checking GPIO use before starting hardware

Use `kct_device_configuration_check_active_peripherals()` to compare the
selected display and enabled touch pins with optional SD-card, USB and I2S
audio pins. The function does not change hardware. Pass `true` only for
peripherals the application is going to start. When two exclusive signals use
one GPIO, the optional conflict report gives the pin and both device names.

The checker allows correctly shared I2C data or clock lines, but not two
unrelated signals using the same pin. A GPIO list cannot detect all real
hardware faults; for live routing use ESP-IDF's GPIO diagnostic tools.
The simple device-session initialiser checks declared pins automatically.

### Wi-Fi, Bluetooth and ESP-NOW board capability

Every MCU-board YAML has a `wireless` section:

```yaml
wireless:
  wifi: supported
  bluetooth_classic: not_supported
  bluetooth_ble: supported
  esp_now: supported
```

Each entry accepts `auto`, `supported` or `not_supported`.

- `auto`: use the running chip to decide whether the radio is available.
- `supported`: this board is expected to provide that radio.
- `not_supported`: this board does not provide that radio type.

The generic board uses `auto` for all four fields. The named ESP32-S3
boards provide Wi-Fi, BLE and ESP-NOW, but not Bluetooth Classic.
The generator rejects an ESP32-S3 claim of Classic support and all invalid
or missing wireless values.

The generated profile contains `wifi_support`, `bluetooth_classic_support`,
`bluetooth_ble_support` and the existing `esp_now_support`. These describe
board hardware, not what the firmware includes or what is currently running.

Applications can call `kct_mcu_controller_boards_check_wifi()`,
`kct_mcu_controller_boards_check_bluetooth_classic()`,
`kct_mcu_controller_boards_check_bluetooth_ble()` or the existing
`kct_mcu_controller_boards_inspect_esp_now()`. These calls do not start a radio.

Do not put Wi-Fi passwords, Bluetooth keys or other secrets in a board YAML
file. Store application credentials separately using an appropriate secure
storage method. See [Microcontroller guide](kct_esp_microcontrollers.md) for
the difference between hardware support and runtime readiness.

<!-- End of file. -->
