<!--
File: kct_esp_microcontrollers.md

Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.

License: GPL-3.0-or-later
-->

# KCT ESP microcontroller discovery and hardware verification

`kct_esp_microcontrollers` reads actual ESP silicon information through
ESP-IDF, records usable memory resources and supports an optional **explicit**
companion-chip probe. `kct_mcu_controller_boards` can compare those
measurements with the board requirements compiled from YAML. Neither
component assumes that a matching processor uniquely identifies a
manufacturer's board.

This guide describes current behaviour and contains no framework release
numbers.

## Responsibilities and boundaries

| Component | Responsibility |
| --- | --- |
| `kct_esp_microcontrollers` | Actual primary chip, revision, cores, ESP-IDF radio capability flags, available flash/heap/PSRAM, runtime heap refresh, companion probing and target GPIO capabilities |
| `kct_device_configuration` | Independent selected display/touch and MCU-board profiles, expected chip, GPIO declarations, memory minima, generators and declarative compatibility checks |
| `kct_mcu_controller_boards` | Runtime profile/hardware comparison, GPIO pad verification, optional trusted board-identity evidence and board pin lookup |

Chip identity, module identity and product identity are different. An ESP32-S3
can appear on a Guition, ESPduino or Keyestudio board. Firmware cannot infer
the product from the ESP chip name. Factory MAC addresses are deliberately
**not** collected, logged or used to infer board identity.

## Public headers and build dependencies

Applications include `kct_esp_microcontrollers.h` for discovery. Applications
that need the full board report also include `kct_mcu_controller_boards.h`.
The microcontroller component depends on ESP-IDF chip information, `spi_flash`,
`heap`, GPIO support and FreeRTOS. The board component additionally depends on
`kct_device_configuration` and the microcontroller component. These are
explicit dependencies in component `CMakeLists.txt` files.

## Detection and capability reporting

Call `kct_esp_microcontrollers_detect()` with a caller-owned
`kct_esp_microcontrollers_snapshot`. The function clears it, uses
`esp_chip_info()` for the primary chip, collects flash and heap measurements,
and reports the number of identified processors. Primary detection returns
`ESP_OK` even if the optional companion is missing. Consult its separate
companion status and error fields.

`kct_esp_microcontrollers_device_snapshot` contains chip model, silicon
revision, core count, feature flags, memory information and field-validity
flags. `feature_source` identifies whether feature values came from ESP-IDF,
a companion report or a chip-model fallback. Primary radio support is derived
from `esp_chip_info_t.features`, not a manually maintained list. Companion
probes may report capability flags themselves; model-based fallback is used
only when the companion omits these flags.

The supported feature categories are Wi-Fi, Bluetooth Low Energy, Bluetooth
Classic and IEEE 802.15.4. These describe *hardware support*, not whether a
network stack or driver is currently running.

`kct_esp_microcontrollers_get_capability_status()` reports `UNKNOWN`,
`UNAVAILABLE`, `AVAILABLE` or `RECORDED_ENABLED`. The existing
`enable_feature()` and `disable_feature()` calls only change
**application-maintained intent flags** in the snapshot; they do not switch
radios on or off. Applications must initialise, verify and shut down ESP-IDF
drivers independently. `validate_required_features()` checks a bitmask of
required capabilities against the snapshot.

`valid_information_flags` must be checked before using optional fields,
particularly companion information. `kct_esp_microcontrollers_get_model_name()`
and `get_companion_search_status_name()` return stable readable strings.

## Wi-Fi and Bluetooth checks

The framework can check a radio without turning it on. The board's YAML
profile says whether the hardware should support Wi-Fi, Bluetooth Classic
or Bluetooth Low Energy (BLE). A separate runtime result says whether the
local firmware includes the driver and whether its controller is running.

On the ESP32-S3, Wi-Fi and BLE are available but Bluetooth Classic is not.
A running Bluetooth controller does **not** prove that a BLE host, service
or remote device is ready. A running Wi-Fi driver does not prove that a
network is connected.

```c
kct_mcu_controller_boards_wireless_report report = {0};
if(kct_mcu_controller_boards_check_bluetooth_ble(&report) == ESP_OK) {
    printf("Board: %s; controller: %s\n",
        kct_mcu_controller_boards_get_wireless_support_name(
            report.configured_support),
        kct_esp_microcontrollers_get_wireless_status_name(
            report.runtime.status));
}
```

For Wi-Fi, call `kct_mcu_controller_boards_check_wifi()`. For Classic
Bluetooth, call `kct_mcu_controller_boards_check_bluetooth_classic()`.
The low-level `kct_esp_microcontrollers_check_wifi()`,
`kct_esp_microcontrollers_check_bluetooth_classic()` and
`kct_esp_microcontrollers_check_bluetooth_ble()` work without a board
profile. Each report includes build support, actual chip support, driver
state and any query error. None starts a service or configures the radio.

## ESP-NOW checks

ESP-NOW sends short wireless messages between supported Wi-Fi devices without
needing a normal Wi-Fi connection. It uses the ESP-IDF `esp_wifi` component.

The selected MCU-board profile also declares ESP-NOW capability in its
`wireless.esp_now` setting. A generic board uses `auto`, which leaves
capability discovery to the chip and the firmware. Known ESP32-S3 boards use
`supported`. This declaration does not start the radio or prove readiness.

For ordinary board-aware applications, use:

```c
kct_mcu_controller_boards_esp_now_snapshot report = {0};
if(kct_mcu_controller_boards_inspect_esp_now(&report) == ESP_OK) {
    printf("Board: %s; live: %s\n",
        kct_mcu_controller_boards_describe_esp_now_support(
            report.configured_support),
        kct_esp_microcontrollers_describe_esp_now(
            report.runtime.state));
}
```

This check needs no board initialisation. It reports the build-selected
board declaration and the live Wi-Fi and ESP-NOW state separately.

The lower-level microcontroller component provides one inspection API:
`kct_esp_microcontrollers_inspect_esp_now()`. It reports a compact state,
any unexpected driver error and the number of registered peers if ready.
The earlier API and its redundant availability flags have been removed.

```c
kct_esp_microcontrollers_esp_now_snapshot esp_now = {0};

if(kct_esp_microcontrollers_inspect_esp_now(&esp_now) == ESP_OK) {
    printf("ESP-NOW: %s\n",
        kct_esp_microcontrollers_describe_esp_now(esp_now.state));
}
```

The query **does not start Wi-Fi or ESP-NOW**, allocate memory, contact
other devices or add peers. Its states distinguish a disabled driver,
missing local Wi-Fi, uninitialised or stopped Wi-Fi, uninitialised ESP-NOW
and an active ESP-NOW driver. Unexpected driver errors are returned and
stored in `error`. An empty peer list can still be active. An active state
proves only local readiness, not that a remote device is reachable.

To enable ESP-NOW in an application, initialise and start Wi-Fi first, then
initialise ESP-NOW through ESP-IDF. Follow Espressif's ESP-NOW guide for peer
setup and communication. The framework only checks readiness; it does not
silently change the application's network configuration.

On ESP32-P4 and other chips without built-in Wi-Fi, this local check does not
assume an external companion can provide ESP-NOW. That requires a separate
transport and an explicit companion capability report.

## Memory and flash information

`kct_esp_microcontrollers_get_memory_information()` returns a copy of the
primary chip's `kct_esp_microcontrollers_memory_information`, populated during
detection.

| Field | Meaning |
| --- | --- |
| `physical_flash_bytes` | Flash size detected through `esp_flash_get_physical_size()`; only valid if `physical_flash_size_valid` is true |
| `configured_flash_bytes` | Configured flash size returned by `esp_flash_get_size()`; only valid if `configured_flash_size_valid` is true |
| `internal_total_bytes`, `internal_free_bytes`, `internal_largest_block_bytes` | Internal eight-bit-capable memory visible to the allocator |
| `dma_total_bytes`, `dma_free_bytes`, `dma_largest_block_bytes` | Internal memory that can be used for DMA allocations |
| `psram_accessible_bytes`, `psram_free_bytes`, `psram_largest_block_bytes` | External memory actually accessible through the capability-aware heap allocator |

Do not interpret zero allocator-visible PSRAM as proof that no PSRAM chip
is physically fitted. The chip may be unavailable, disabled, not initialised
or not exposed to the heap. The component intentionally avoids making a
physical PSRAM-presence claim without reliable evidence. Flash read failures
preserve an explicit invalidity flag rather than presenting zero as a measured
size.

Call `kct_esp_microcontrollers_refresh_runtime_information()` to refresh heap
totals/free/largest allocations without replacing the primary silicon
identification, companion record or recorded feature intent. A refresh does
not interrogate the flash chip again.

`kct_esp_microcontrollers_format_diagnostic()` writes a short, non-identifying
textual report into a caller-owned buffer, usable on a serial terminal,
display or in a remote diagnostics system. It does not include MAC addresses
or other persistent chip identifiers. Truncation returns `ESP_ERR_INVALID_SIZE`.

## Memory checkpoints and comparison

For short-lived measurement, use the lightweight, caller-owned
`kct_esp_microcontrollers_memory_checkpoint` instead of retaining an entire
chip-and-companion snapshot. The checkpoint contains current free memory,
minimum free memory since ESP-IDF heap initialisation, largest contiguous
allocations and total allocator-accessible memory for three allocation classes:

- **Internal eight-bit RAM:** general allocations requiring internal memory.
- **Internal DMA-capable RAM:** allocations suitable for DMA peripherals.
- **PSRAM:** external, eight-bit-capable memory accessible through ESP-IDF's
heap.

**Internal and DMA totals overlap** and must not be added to calculate total
physical memory. A PSRAM total of zero means none is accessible through this
heap allocator, not that the hardware necessarily lacks installed PSRAM.

Capture checkpoints before and after a selected operation:

```c
kct_esp_microcontrollers_memory_checkpoint before;
kct_esp_microcontrollers_memory_checkpoint after;
char memory_report[256];

if(kct_esp_microcontrollers_capture_memory_checkpoint(&before) == ESP_OK) {
    // Initialise the display, touch or other hardware here.

    if(kct_esp_microcontrollers_capture_memory_checkpoint(&after) == ESP_OK &&
       kct_esp_microcontrollers_format_memory_change(
           &before, &after, memory_report, sizeof(memory_report)) == ESP_OK) {
        printf("%s\n", memory_report);
    }
}
```

`kct_esp_microcontrollers_format_memory_checkpoint()` provides a single
readable summary of the captured state. `format_memory_change()` reports
**signed** changes in internal free memory, DMA-capable free memory, largest
available DMA allocation and free PSRAM. Negative changes mean that less
memory was available at the second measurement; that alone does not prove a
leak. Neither function allocates a buffer: the application supplies its own.

The minimum-free values are ESP-IDF low-water marks since heap initialisation.
They are **not** limited to the interval between calls. The memory checkpoint
is not a substitute for `idf.py size`, `idf.py size-components`, FreeRTOS task
stack high-water monitoring or measurements on actual hardware. Inspect task
stacks separately before reducing their size; do not infer stack savings from
heap checkpoints alone.

## GPIO capability checks

`kct_device_configuration_gpio_is_valid_for_chip()` validates *declared* GPIO
numbers using the configured chip family. It treats `GPIO_NUM_NC` as an
explicitly unassigned connection, rejects unavailable ESP32-S3 pins and checks
input/output direction where documented. The shared helper is used by the
configuration validator and MCU-board component, replacing duplicated
range logic.

`kct_esp_microcontrollers_gpio_is_usable()` checks the current ESP-IDF target's
actual GPIO capabilities with `GPIO_IS_VALID_GPIO` or
`GPIO_IS_VALID_OUTPUT_GPIO`. The board verifier applies input or output
checks to its mapped pins. Pin availability is not proof of safe board routing:
check strapping-pin state, physical wiring and power requirements separately.
GPIO45 is a strapping pin on ESP32-S3, even though some Guition boards also
use it for display chip select.

The integrated-profile validator rejects conflicting display, onboard
fixed-purpose, onboard LED and UART allocations. Deliberate aliases for board
headers and shared I²C/SPI peripheral connections are not blindly treated as
conflicts; driver ownership remains the application's responsibility.

## MCU-board profile requirements and report

Each MCU-controller-board YAML includes the required `requirements` section:

```yaml
requirements:
  minimum_flash_bytes: 0
  minimum_accessible_psram_bytes: 0
```

Both keys use non-negative byte counts. A zero value means the profile does not
require that resource to be checked. The generator rejects missing, repeated,
unknown or invalid keys. Values are emitted into the generated
`kct_device_configuration_mcu_controller_boards_build_configuration` as
`minimum_flash_bytes` and `minimum_accessible_psram_bytes`.

`kct_mcu_controller_boards_verify_hardware()` compares a detected snapshot
against the selected board's chip declaration, GPIO restrictions, integrated
display/profile compatibility and minimum flash/accessible-PSRAM requirements.
It returns a structured `kct_mcu_controller_boards_hardware_report` containing
measurements, configured thresholds, validity flags, the profile validation
result, chip match, GPIO result and board identity confidence.

The report status means:

- **COMPATIBLE:** All currently testable requirements are satisfied. It does
  *not* prove the product identity.
- **INCOMPATIBLE:** A measurable requirement or a profile/pin rule demonstrably
  failed.
- **INCOMPLETE:** A required measurement or adequate profile information is
  missing. The deliberately generic board falls into this category.
- **UNAVAILABLE:** A valid primary-chip detection snapshot was not provided.

`kct_mcu_controller_boards_initialize()` now performs verification before
reporting success; confirmed mismatches return `ESP_ERR_NOT_SUPPORTED`, while a
generic or otherwise incomplete profile remains usable with an explicit
incomplete report. `get_hardware_report()` returns the stored report.
`format_hardware_report()` formats the status without claiming product
identity from the chip alone.

### Guition resource threshold and GPIO correction

The GUITION JC4827W543C profile declares at least **4 MiB physical flash**
and **6 MiB allocator-accessible PSRAM**. The latter is deliberately below
the nominal 8 MiB PSRAM module size because some memory can be reserved or
unavailable to normal allocations. These checks establish *usable resources*,
not proof of the installed module part number.

Guition's display profile already uses GPIO45 for display chip select. The
previous MCU-board YAML also labelled GPIO45 as an onboard LED and RGB LED
data pin. Those unverified LED declarations are now **-1**, preventing an
impossible simultaneous assignment. Confirm the actual PCB revision before
assigning new onboard signals.

## Companion discovery and readiness

A companion probe is a typed callback:

```c
esp_err_t companion_probe(
    kct_esp_microcontrollers_device_snapshot *companion_snapshot);
```

1. Initialise the configured transport (SPI, UART, SDIO or another
   board-specific link) in application code.
2. Register the callback through
   `kct_esp_microcontrollers_register_companion_probe()`.
3. Call `kct_esp_microcontrollers_set_companion_probe_ready(true)`
   **only after the transport is ready**.
4. Call `detect()` to detect the primary and optionally invoke the ready
   companion probe; or call `search_for_companion()` to retry after readiness
   changes.

Probes are supported on any primary chip when explicitly registered. ESP32-P4
reports a companion requirement because it has no built-in Wi-Fi/Bluetooth;
this does not automatically initiate an unconfigured bus search. The status
distinguishes NOT_REQUIRED, NOT_CONFIGURED, NOT_READY, FOUND, NOT_FOUND and
FAILED. A failed or malformed companion response does not erase a valid primary
chip. Probe callbacks must supply at least the companion chip model and core
count, and set the corresponding field-validity bits. Transport errors and
missing devices are distinguished. `unregister_companion_probe()` clears the
callback and readiness state.

The framework never scans arbitrary buses, resets unexplained connected
devices or assumes a remote record was directly measured by the primary
chip. Companion-reported information is labelled as such.

## Optional physical-board identity evidence

By default every board name is **configured only**. When hardware offers a
trustworthy identifier, an application can explicitly invoke
`kct_mcu_controller_boards_verify_board_identity()` with a typed callback
that writes an identifier into a provided buffer. The callback may inspect
an application-provisioned board ID or an appropriate documented peripheral.
An exact ID match changes the report to `IDENTITY_CONFIRMED`; a different ID
becomes `IDENTITY_CONFLICT` and a hardware mismatch. An unavailable probe
does not silently convert a configured name into a verified identity. Use an
exact PCB-revision-aware ID where applicable; never treat an ESP chip model
or factory MAC address as proof of a board manufacturer.

## Example use

```c
#include <stdio.h>

#include "kct_esp_microcontrollers.h"
#include "kct_mcu_controller_boards.h"

void app_main(void)
{
    kct_esp_microcontrollers_snapshot actual_hardware;

    if(kct_esp_microcontrollers_detect(&actual_hardware) != ESP_OK) {
        return;
    }

    char description[256];

    if(kct_esp_microcontrollers_format_diagnostic(
            &actual_hardware, description, sizeof(description)) == ESP_OK) {
        printf("%s\n", description);
    }

    kct_mcu_controller_boards_hardware_report report;

    if(kct_mcu_controller_boards_verify_hardware(&actual_hardware, &report) ==
        ESP_OK &&
       kct_mcu_controller_boards_format_hardware_report(
           &report, description, sizeof(description)) == ESP_OK) {
        printf("%s\n", description);
    }
}
```

This example reads actual chip information and a configured profile, but does
not claim to have discovered the physical board.

## Source references

The implementation uses Espressif's public chip information, flash,
heap-capability and GPIO APIs.

| API | Official ESP-IDF documentation |
| --- | --- |
| Chip and system information | [System API](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-reference/system/misc_system_api.html) |
| Physical flash | [SPI flash API](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-reference/peripherals/spi_flash/index.html) |
| Memory allocation | [Heap memory API](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-reference/system/mem_alloc.html) |
| GPIO capabilities | [GPIO API](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-reference/peripherals/gpio.html) |

The framework's public headers remain the definitive contract for its API.

## Retaining optional companion information

The standalone detection API still returns a full primary/companion snapshot.
Board objects instead retain only primary-chip data by default and can accept
caller-owned companion storage when the application needs it. The combined
touch/display object retains the primary chip only. See
[kct_structure_memory.md](kct_structure_memory.md) for the ownership and
reconstruction rules.

## Lightweight memory budgets and CSV measurements

Use `kct_esp_microcontrollers_check_memory_budget()` before a memory-heavy
operation. A zero budget field disables the corresponding check. The budget
can inspect free internal RAM, free DMA memory, free PSRAM, and the largest
contiguous blocks in each category. The caller-owned
`kct_esp_microcontrollers_memory_checkpoint` provides all these figures;
no allocation or monitor task is created.

For operations that can use smaller temporary buffers, call
`kct_esp_microcontrollers_choose_adaptive_buffer_size()` with the free
space and largest block for the intended heap capability. Supply a preferred
size, minimum size, required length alignment and optional free-space
reserve. It selects an allocation size without allocating memory. The
allocation may still fail if another task consumes memory, so an application
should retry smaller sizes or return `ESP_ERR_NO_MEM` safely.

The QSPI and parallel RGB display drivers use this policy automatically.
See [kct_memory_optimisation.md](kct_memory_optimisation.md) for its practical
behaviour and the importance of measuring on real hardware.

Use `kct_esp_microcontrollers_format_memory_csv()` to produce a tagged
single-line measurement in a caller-supplied buffer. Only letters, digits,
hyphens and underscores are accepted in tags, avoiding malformed CSV rows.
Combine this with the existing before/after checkpoint diagnostics to
measure startup costs and compare Debug with Release on the actual target.

<!-- End of file. -->

## Per-core CPU utilisation

Enable `CONFIG_FREERTOS_USE_TRACE_FACILITY` and `CONFIG_FREERTOS_GENERATE_RUN_TIME_STATS`
in `idf.py menuconfig` (FreeRTOS runtime statistics). Prefer the ESP timer statistics clock
for stable intervals. Existing builds retain their configuration; the API returns
`ESP_ERR_NOT_SUPPORTED` when either option is disabled. Include
`kct_esp_microcontrollers_cpu_diagnostics.h` and zero-initialize a diagnostics object.
Call `kct_esp_microcontrollers_sample_cpu_diagnostics()` approximately once per second from
one task. The first successful sample establishes a baseline. When `interval_valid` is true,
`busy_permille[core]` reports non-idle scheduled time from 0 to 1000 for each core. Divide
by ten for percent. The number of available cores is reported in `core_count`.

The function captures FreeRTOS task statistics, matches idle tasks by handle, and temporarily
allocates a task snapshot; it does not create tasks or pin them. Do not call in a hot path.
This is an estimate of scheduler-accounted non-idle time, not hardware cycle accounting.
Interrupt execution may be attributed to the interrupted task. Task runtime counters may
lag until context switch; inconsistent intervals and counter wrap are discarded. The snapshot
can fail if tasks are created concurrently; retry at the next sampling interval.
