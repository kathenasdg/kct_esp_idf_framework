<!--
File: kct_build_configuration.md

Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.

License: GPL-3.0-or-later
-->

# KCT ESP-IDF build configuration

## Purpose

The framework's independent ESP-IDF examples use a single CMake setting to
choose a development-friendly Debug build or a performance-optimised Release
build. This is an application build setting, not a runtime device feature.

All examples include `cmake/kct_build_configuration.cmake` before the ESP-IDF
`project.cmake` file and call `kct_build_configuration_verify()` immediately
after `project()`. Standalone applications using the framework's components may
use the same arrangement; the components themselves do not impose a build mode.

## FreeRTOS worker affinity

The existing scheduler-managed affinity remains the default for all workers. On dual-core
ESP32 and ESP32-S3 builds, applications can choose the core for independent worker tasks:

| CMake setting | Affected worker | Default |
| --- | --- | --- |
| `KCT_LVGL_FLUSH_TASK_CORE` | Serial display fallback flush worker | `any` |
| `KCT_AUDIO_WRITER_TASK_CORE` | Audio demonstration PCM writer | `any` |
| `KCT_MOTION_WORKER_TASK_CORE` | Simulated motion demonstration | `any` |

Each accepts `any`, `0` or `1`. A core-1 request on a single-core build falls back to
scheduler-managed affinity. Priorities, stack sizes and ownership rules are unchanged.
For example, with the application owner on core 0, try:

```sh
idf.py -DKCT_LVGL_ASYNC_FLUSH=ON -DKCT_LVGL_FLUSH_TASK_CORE=1 build
idf.py -DKCT_AUDIO_WRITER_TASK_CORE=1 build
idf.py -DKCT_MOTION_WORKER_TASK_CORE=1 build
```

The native serial LVGL path has no flush worker, so its affinity setting applies only to
worker fallback. The motion demo publishes its latest visual snapshot with a one-element
FreeRTOS overwrite queue; it does not discard motion-control updates.

Verify the application owner core and interrupt/task placement before choosing affinity.
Compare frame rate, flush latency, PCM stalls, idle time per core and stack high-water marks
against `any`. Pinning may reduce migration or contention but can also overload a core.
USB and hardware motion interrupt placement are not changed by these switches.

## Build modes

| Setting | Debug (default) | Release |
| --- | --- | --- |
| `KCT_BUILD_TYPE` | `debug` | `release` |
| Application optimisation | ESP-IDF `-Og` | ESP-IDF `-O2` |
| Bootloader optimisation | ESP-IDF `-Og` | ESP-IDF `-O2` |
| Default logging level | Debug | Warning |
| Assertions | Enabled | Enabled |
| LVGL demos/examples | Disabled by default | Disabled by default |
| ESP-IDF configuration file | `sdkconfig` | `sdkconfig.release` |
| ESP-IDF defaults overlay | `cmake/sdkconfig.debug.defaults` | `cmake/sdkconfig.release.defaults` |

These modes use ESP-IDF's Kconfig compiler options rather than overriding the
compiler flags in each component. ESP-IDF continues to generate the normal
debug symbols for the firmware, including for Release. Release does **not**
disable assertions. Its reduced logging limits routine information-level
messages, while retaining warnings and errors.

## Using the switch

From the directory of any example:

```sh
# Configure and build Debug (the default for a fresh build).
idf.py build

# Choose Release explicitly.
idf.py -DKCT_BUILD_TYPE=release build

# Return to Debug explicitly.
idf.py -DKCT_BUILD_TYPE=debug build
```

CMake remembers the selected mode. An ordinary `idf.py build` continues using
the last mode selected in that build directory; omitting the argument does not
reset a cached Release choice. Mode values are case-insensitive, but the only
accepted names are `debug` and `release`. Any other value is rejected during
CMake configuration.

For distinct output directories, use:

```sh
idf.py -B build/debug -DKCT_BUILD_TYPE=debug build
idf.py -B build/release -DKCT_BUILD_TYPE=release build
```

Each build directory has its own CMake cache and compiled output. The Debug
configuration is stored in the example's original `sdkconfig` file, preserving
existing Debug configuration choices. The Release configuration is stored in
`sdkconfig.release`. Neither configuration is part of the framework archive.
Both generated files are ignored by Git and removable using the framework's
`clean_build_artifacts.zsh` script.

## Profile selection and existing application settings

The build mode does not change the independent profile selectors:

```sh
idf.py -DKCT_BUILD_TYPE=release \
       -DKCT_DEVICE_CONFIGURATION_DEVICE=guition_jc4827w543c \
       -DKCT_MCU_CONTROLLER_BOARDS_DEVICE=guition_jc4827w543c \
       build
```

Before flashing Release firmware, review its target, flash/PSRAM, partition,
security and hardware settings with `idf.py menuconfig` in the selected mode.
New Release configurations start from ESP-IDF and project defaults, not from
changes previously saved only in the Debug `sdkconfig` file. A shared
`'sdkconfig.defaults'` can be used for settings that must apply to both modes;
the mode-specific defaults file is applied last. Explicitly provided
`SDKCONFIG_DEFAULTS` lists are preserved and extended by the KCT mode overlay.

ESP-IDF applies defaults only to new or previously unspecified settings.
An existing Debug `sdkconfig` that selects anything other than `-Og` for
**either** the application or bootloader is rejected with a fatal CMake
error. The error identifies the specific Kconfig selection that is missing.
Release likewise rejects any optimisation choice other than `-O2` for
**either** binary. These checks cannot be bypassed by accepting warnings.

To fix a mismatch without losing other saved project configuration, inspect
`CONFIG_COMPILER_OPTIMIZATION_*` and
`CONFIG_BOOTLOADER_COMPILER_OPTIMIZATION_*` in the selected `sdkconfig` and
set both optimisations to the required choice (removing conflicting selections).
Alternatively, back up `sdkconfig` (or `sdkconfig.release` for Release), remove
the generated configuration and regenerate it from defaults. The latter
option will not preserve previously saved menuconfig choices.
`idf.py fullclean` does not remove the saved configuration.

## Using the shared configuration in another application

Include the shared helper in the application's top-level CMake file, before
ESP-IDF, and verify its result after declaring the project:

```cmake
cmake_minimum_required(VERSION 3.22)

include("/path/to/kct_esp_idf_framework/cmake/kct_component_discovery.cmake")
include("/path/to/kct_esp_idf_framework/cmake/kct_build_configuration.cmake")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)

project(my_kct_application)

kct_build_configuration_verify()
```

The discovery helper makes all framework components available to ESP-IDF;
only components listed by the application and their required dependencies
are compiled. Keep application-specific `REQUIRES` entries in its `main`
component as normal. The build helper uses the application's
`CMAKE_SOURCE_DIR` for its configuration filenames, not the framework folder.

## Optional smaller component builds

Normal applications include the complete framework behaviour. If you know
that an application will use only one display transport, you can avoid
compiling the other display transport implementations:

```sh
idf.py -DKCT_DISPLAY_BACKENDS=qspi build
```

The available choices are `all` (the default), `qspi`, `spi`, `rgb` and
`software_spi`. Choose `all` when your application needs different displays
or selects a display manually. The smaller choices return a clear error if
you try to use an excluded display transport.

### Native SPI and QSPI transfers

Enable the native asynchronous display API explicitly:

```sh
idf.py -DKCT_DISPLAY_NATIVE_ASYNC=ON build
```

The default is OFF. The NV3041A and CO5300 QSPI backends and ST7796S hardware SPI support this API.
Existing synchronous drawing functions remain available and use transport staging buffers
for DMA payloads.

The API queues one rectangle, with synchronous address-window setup and an interrupt-driven
pixel transfer. The caller supplies a stable `kct_display_controllers_transfer` descriptor
and a tightly packed, panel-order (high byte first) RGB565 buffer. The buffer must be
DMA-capable and four-byte aligned; the payload length must be a multiple of four and at most
512, 2048 or 8192 bytes for the low-memory, balanced or performance resource profile.
The driver may enforce additional alignment requirements. No byte swapping or staging copy
is performed by the framework. The driver rejects unsuitable buffers instead of copying them.

Example (task context, with an initialized SPI or QSPI display and DMA-capable pixel buffer):

```c
kct_display_controllers_transfer transfer = {0};
esp_err_t result = kct_display_controllers_transfer_submit(display,
    0u, 0u, 1u, 1u, dma_pixels, 8u, &transfer);
if(result == ESP_OK) {
    result = kct_display_controllers_transfer_wait(display, portMAX_DELAY);
}
```

The owner must not release or modify the descriptor or pixels until collection succeeds.
A zero-tick wait polls; a timeout leaves ownership outstanding and must be followed by another
wait. Cancel drains the transfer rather than aborting hardware or reversing the display update.
Other mutating public display operations, including deinitialization, reject pending transfers.
Serialize submit/wait/cancel at the application level; do not share the descriptor across devices.
For unsupported buffers or larger rectangles use the existing synchronous RGB565 drawing API
with native-order pixels. LVGL integration additionally requires its asynchronous option.

### Native LVGL serial flushing

Enable both options to use native asynchronous transfers from two LVGL partial draw buffers:

```sh
idf.py -DKCT_DISPLAY_NATIVE_ASYNC=ON -DKCT_LVGL_ASYNC_FLUSH=ON build
```

Both options default to OFF. The native path uses two internal DMA-capable buffers, capped
to whole rows within one transport chunk (including when explicit buffer rows are requested).
If two suitable buffers cannot be allocated, or a full row cannot fit, the existing worker
path remains available. Unsupported rectangles and rejected DMA admissions use synchronous
drawing. Native RGB framebuffer rendering is unchanged.

LVGL's owner swaps RGB565 bytes in place before submitting and restores host order after
collecting completion. The native path has no separate worker stack, queue or semaphore.
The final flush is still joined by process(), and teardown drains before freeing memory.
If collection fails, the owner records the error and retries with a scheduler yield; a
persistent hardware failure may block processing or teardown rather than release live DMA
memory. Do not share the display with another logical transfer owner while LVGL is active.
Smaller buffers can increase address-window overhead; measure throughput and internal heap
on each target when selecting this mode.


Applications that never check Wi-Fi, BLE or ESP-NOW readiness can also leave
out the optional wireless driver checks:

```sh
idf.py -DKCT_ENABLE_WIRELESS_CHECKS=OFF build
```

The wireless status functions remain callable but report that their driver
checks were not included. To restore the usual behaviour, set this option
to `ON`. These are build options only; they do not start a radio or change
the board's hardware capabilities. Use fresh build directories when
comparing firmware size and build time.

## Testing

`framework_tests/build_all_configurations.zsh` builds supported profile and
application combinations in Debug and Release modes. It keeps a separate
build directory for each application and mode, and reuses unchanged compiled
files when switching hardware profiles. This makes repeated builds faster.
Each profile is still passed to CMake, so its generated wiring is updated.

To keep build directories between runs, set `KCT_MATRIX_BUILD_ROOT` to a
folder on your computer. To check every combination using a fresh build,
set `KCT_MATRIX_CLEAN_EACH=1`. Clean builds take longer.

The matrix and `framework_tests/ci/target_build_matrix.zsh` automatically
use CCache when it is installed. CCache is an optional compiler cache that
avoids recompiling unchanged source files. To disable it, set
`IDF_CCACHE_ENABLE=0` before running either script.

For example, from the framework folder:

```sh
# Reuse build files between complete matrix runs.
KCT_MATRIX_BUILD_ROOT=/tmp/kct-build-cache \
    zsh framework_tests/build_all_configurations.zsh

# Check that every configuration also builds from an empty directory.
KCT_MATRIX_CLEAN_EACH=1 \
    zsh framework_tests/build_all_configurations.zsh
```

The host-side tests check CMake mode selection, invalid values, all 14
example configurations, profile isolation and Release optimisation rules.
An installed ESP-IDF toolchain is needed for target builds. No host-side
configuration check proves that Release firmware runs correctly on hardware.

<!-- End of file. -->
