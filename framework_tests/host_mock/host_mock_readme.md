<!--
File: framework_tests/host_mock/host_mock_readme.md

Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.

License: GPL-3.0-or-later
-->

# Host regression tests

The host suite compiles real framework C code against small, deterministic
stand-ins for ESP-IDF, FreeRTOS, LVGL and hardware drivers. You can run it
without an ESP32 board or an installed ESP-IDF target toolchain. It checks
software behaviour, not physical hardware.

## Running the suite

From the framework's top-level folder, use:

```sh
zsh framework_tests/host_mock/test_mock_run.zsh
```

Clang is the default. To use GCC or enable the optional address and
undefined-behaviour sanitiser checks:

```sh
CC=gcc zsh framework_tests/host_mock/test_mock_run.zsh
KCT_TEST_SANITIZE=1 zsh framework_tests/host_mock/test_mock_run.zsh
```

ZSH, Python 3 and a host C compiler supporting GNU C17 are required. Some
checks also use CMake. Invoke the script with `zsh`, not `sh`. It resolves the
framework root automatically, uses a unique temporary directory and removes
its generated executables when the run ends. The compiler enables `-Wall`,
`-Wextra`, `-Werror` and `-Wpedantic`.

The runner first checks file headers and end markers, source line widths,
and the framework's C comment conventions. Those checks can be run
independently:

```sh
python3 framework_tests/check_file_style.py
python3 framework_tests/check_line_width.py
```

## What the fifteen stages test

| Stage | Focus | Checks |
| --- | --- | --- |
| 1 | Version metadata | Four version parts and array order |
| 2 | Public headers | Display include order, GPIO types and structure layout |
| 3 | Display, motor and CNC | QSPI, SPI and RGB drawing; motor and CNC safety/teardown |
| 4 | GT911 and FT6336U touch | Reset timing, contacts, coordinates and I2C ownership |
| 5 | CST816S and CST9220 touch | Register protocols, reports, releases and reset behaviour |
| 6 | Device configuration | YAML generation, profiles, SPI host and GPIO validation |
| 7 | Hardware discovery | Chip, memory, wireless, ESP-NOW and board identity checks |
| 8 | Build configuration | Debug/Release, optimisation, app matrix and build reuse |
| 9 | Application setup | Generated profiles, display and touch initialisation |
| 10 | Application lifecycle | Entry-point builds, touch ownership and WAV/MP3/Ogg tests |
| 11 | SD-card | GPIO mapping, SPI bus ownership, file I/O and cleanup |
| 12 | Device session | Optional storage, error reports and memory helpers |
| 13 | Motion | Joint safety, steps, integer two-link geometry and biped checks |
| 14 | LVGL | Drawing buffer, touch, widgets, FPS and visual simulations |
| 15 | USB Host | USB storage insertion, mounting, file I/O and removal |

### Device drivers and display tests

The display checks verify NV3041A and CO5300 QSPI command bytes, RGB565
ordering, repeated colour fills and pixel-stream continuity. They exercise
two-buffer DMA transfers and bounded fallbacks, as well as SPI/RGB panels
including ST7701S, ST7796S and ST7262. Motor tests include safe enable and
disable outputs, TMC2208 UART frame checks, CNC stepping and end-stop guards.

Touch tests exercise GT911, FT6336U, CST816S and CST9220 with simulated I2C
traffic. The different CST9220 firmware protocols remain tested because they
represent real device behaviour, not a deprecated public interface.

### Configuration and wireless tests

The tests compile the YAML generators, check generated profiles and reject
invalid wiring and unsupported SPI host selections. Wireless checks use the
same CMake-selected implementation families as the components: supported
Wi-Fi, Bluetooth Classic, BLE and ESP-NOW, plus unavailable implementations.
The board's declared capability is kept separate from runtime readiness.

Build-configuration tests run without ESP-IDF using a small CMake project
stub. They check Debug and Release for all 14 examples, optimisation-level
requirements, invalid mode values and build reuse.
An actual ESP-IDF target build is still required to verify linking.

### Memory, audio, motion and graphics tests

Memory checks include free heap measurements and caller-owned checkpoints.
The audio tests use the three embedded WAV, MP3 and Ogg fixtures with
controlled I2S/decoder mocks, including partial writes and failures.
Motion tests cover integer millidegree limits, fractional-rate step timing,
compact joint storage and two-link geometry. LVGL tests check adaptive
RGB565 drawing buffers, screen flushes and touch input, plus the STOP,
GUI Overkill, Colorworks and simulated wrist applications.

### Storage and lifecycle tests

SD-card tests exercise the selected YAML pins and SPI host, FAT mounting,
streaming and error cleanup. USB Host tests simulate drive insertion,
mounting, reading, writing, removal and reconnecting. Device-session tests
check partial startup failure, preservation of ownership for cleanup retries
and optional storage failures that do not discard a working display.

## Scope and limitations

These are **host-side regression checks**, not hardware certification.
Mocks cannot prove actual GPIO capabilities, DMA timing, PSRAM allocation,
LCD scan-out, motor pulse timing, touch orientation, USB VBUS power or safe
movement. A passing host suite does not guarantee an ESP-IDF target build.

For target builds, use `framework_tests/build_all_configurations.zsh` and
`framework_tests/ci/target_build_matrix.zsh` with an installed ESP-IDF
environment. For physical checks, use suitable hardware and the relevant
application `readme_build.txt`. The
[framework test index](../readme.md) describes the other test tools.

<!-- End of file. -->
