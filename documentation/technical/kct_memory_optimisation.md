<!--
File: kct_memory_optimisation.md

Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.

License: GPL-3.0-or-later
-->

# KCT memory optimisation and measurement

This document explains the framework's low-memory display transfer strategy
and the recommended method of measuring actual internal RAM usage. It is
independent of framework release numbers.

## Adaptive memory for drawing

The framework chooses pixel-transfer buffer sizes from available memory
and tries smaller allocations where necessary. QSPI normally reserves a
reusable pair of buffers at display initialisation; other transfers may
allocate temporary buffers when an operation runs. LVGL uses its own
separate, width-based drawing buffer. Applications can use the existing
drawing APIs without calculating these sizes themselves.

A buffer must fit both the total free space and the **largest single free
block**. The framework also keeps a small reserve (currently 2,048 bytes)
so a drawing operation does not intentionally exhaust the reported heap.
These limits are a cautious starting policy, not a guarantee of remaining
memory: allocator metadata and other tasks can consume memory concurrently.
Measure and adjust the policy on supported hardware when required.

If the allocator refuses a buffer that appeared to fit, the framework tries
smaller valid buffers. If even the minimum is unavailable, the operation
returns `ESP_ERR_NO_MEM` without allocating anything permanently. The display
must not be deinitialised or have its ownership discarded as a side effect.

### QSPI display transfers

The NV3041A and CO5300 QSPI drivers first try to reserve **two reusable
DMA-capable buffers**, each up to **8,192 bytes**, when the display opens.
This fast path queues successive parts of large pixel transfers and avoids
reallocating buffers on every redraw. Their size may be reduced to fit the
available internal DMA memory while retaining a 2,048-byte reserve. The
buffers remain owned by the display until it is closed.

If the pair cannot be allocated, the driver uses bounded temporary DMA
buffers for each transfer instead; these also shrink when necessary.
Applications may explicitly supply their own DMA-capable 512-byte scratch
buffer, which selects the synchronous single-buffer path. RGB565 chunks
are kept DMA-compatible and the panel byte order is preserved.

All chunks in one pixel stream retain the same chip-select session and
command header; smaller buffers only increase the number of data chunks.
The optional caller-supplied 512-byte scratch buffer is owned by the
application and must remain valid until the setting is cleared or the
display is deinitialised. It is not automatically enlarged.

Long register parameters must remain in one transaction. The driver
allocates any required DMA staging memory *before* sending the register
command, so a failed allocation cannot start a partial command.

### Parallel RGB display fills

ST7701S and ST7262 RGB565 fills write directly into the driver-owned native
framebuffer. No temporary tile or persistent RGB scratch allocation is used.
One driver submission publishes the dirty rectangle and performs the driver's
cache writeback. LVGL also borrows this single full-screen framebuffer rather
than allocating a separate draw buffer. RGB setup fails if the framebuffer or
its required layout is unavailable; there is no staged rendering fallback.
Concurrent LCD scanout can produce visible tearing.

### Memory budgets and buffer sizing for advanced applications

`kct_esp_microcontrollers_check_memory_budget()` can check the largest
contiguous internal and PSRAM blocks, and the total free DMA memory, as well
as the previous free-space requirements. A zero limit disables each check.
The existing `kct_esp_microcontrollers_capture_memory_checkpoint()` reports
all the required figures.

`kct_esp_microcontrollers_choose_adaptive_buffer_size()` provides the
same buffer-sizing logic to applications that need it. Supply the free
space and largest block for the *same heap capabilities* you will allocate
from, alongside a preferred size, minimum size, length alignment and
optional reserve. This helper allocates nothing, and clears the returned
size on failure. The actual allocation can still fail; retry smaller
buffers or return `ESP_ERR_NO_MEM` without changing application state.

Internal RAM and DMA-capable RAM overlap, and should not be added together.
For a DMA operation, check the internal DMA-capable heap specifically. For
a buffer that requires external PSRAM, check the PSRAM heap specifically.

## Measuring memory on real hardware

Capture `kct_esp_microcontrollers_memory_checkpoint` values before and after
initialising the required components. Compare free internal RAM, free
internal DMA-capable RAM and free PSRAM separately. Keep track of the
largest available DMA allocation, as fragmentation can cause a large
transfer to fail even when total free memory seems sufficient. These
capability classes overlap and must not be summed.

Low-water values describe the period since ESP-IDF heap initialisation and
are not reset by checkpoints. Use the ESP-IDF heap tracing and task stack
high-water facilities to investigate allocations and task stacks in detail.
Compare the same operation, build mode, display content and profile before
concluding that an optimisation improves overall performance.

For linked binary memory and flash use:

```sh
idf.py build
idf.py size
idf.py size-components
idf.py size-files
```

These analyses require the actual ESP-IDF target build. Host regressions
validate buffer boundaries and protocol correctness, but do not measure
physical allocator overhead, DMA timing or rendering speed.

## Per-component firmware memory analysis

Run `framework_tests/component_memory_usage.zsh` from the framework root,
after activating ESP-IDF, to build an example and record the linked
components' static RAM and flash usage. For example:

```sh
zsh framework_tests/component_memory_usage.zsh \
    display_touch_and_sdcard_controller_test
zsh framework_tests/component_memory_usage.zsh \
    display_touch_and_sdcard_controller_test build/release
zsh framework_tests/component_memory_usage.zsh \
    display_touch_and_sdcard_controller_test build esp32s3
```

The script selects the example's own build directory, rather than accidentally
using an unrelated build cache at the framework root. For a new example build,
it defaults to ESP32-S3 if no existing configuration or environment target has
been selected. Supply the third argument to choose another target, or set
`IDF_TARGET` before running the script.

Reports are retained under `memory_reports/<example>/<timestamp>/` and are
excluded from version control. These are linked-image measurements, not the
runtime heap, DMA buffer peak or task stack consumption.

Some ESP targets do not provide an RGB LCD peripheral. RGB panel drivers return
an unsupported result on those targets, while other display transports remain
available. The project's selected ESP-IDF target must still match the actual
microcontroller before flashing.

## Configuration and object layout

The display configuration borrows optional RGB wiring/timing settings
through a pointer. Board runtime objects borrow immutable generated GPIO
mappings, and microcontroller snapshots retained by board and composite
objects use compact primary-chip storage. For pointer lifetime requirements,
public API migration and configuration ownership, see
[memory layout and ownership](kct_structure_memory.md).

## QSPI performance under memory pressure

When the reusable two-buffer fast path is unavailable, a large QSPI pixel
transfer requires a temporary DMA block of at least 64 bytes. This avoids
excessive tiny SPI transfers. Small transfers can still use four-byte
buffers. If suitable internal RAM is unavailable, the transfer reports a
memory error instead of sending the pixel data. Applications can explicitly
provide their own reusable 512-byte DMA scratch memory.

Compare drawing speed, available internal DMA memory and PSRAM on your
actual board before changing these limits. The two-buffer QSPI path can
reserve up to 16 KiB of internal DMA-capable RAM while the display is open;
this is intentional and differs from the one-transfer temporary path.

For serial displays, LVGL targets a roughly 16 KiB RGB565 drawing buffer
in the default balanced profile, preferably in PSRAM. At 480 pixels wide
this is 17 rows (16,320 bytes). RGB panels instead use their native driver
framebuffer. The serial LVGL drawing buffer and QSPI DMA buffers serve
different purposes:
do not add them as if they always consume the same heap capabilities.
<!-- End of file. -->
