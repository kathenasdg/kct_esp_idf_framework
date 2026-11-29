<!--
File: documentation/technical/kct_device_session.md

Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.

License: GPL-3.0-or-later
-->

# KCT device session

## Purpose

The device session offers the shortest path from a selected YAML hardware
profile to the application's main loop. Applications need not repeat display,
touch or microSD wiring in C. All state is held in one caller-owned structure.
No new background task, heap-allocated session or permanent framebuffer is
created by this layer.

Use `kct_device_session` for an integrated display and touch device. The
underlying individual components remain available for applications requiring
manual bus ownership, custom start-up sequences or unsupported panels.

## Select your hardware

From the combined example project, select the actual device and MCU-board
profiles using CMake options:

```sh
idf.py set-target esp32s3
idf.py -DKCT_DEVICE_CONFIGURATION_DEVICE=guition_jc4827w543c \
    -DKCT_MCU_CONTROLLER_BOARDS_DEVICE=guition_jc4827w543c build
```

These settings select expected hardware. The ESP chip alone does not prove
which manufacturer's board is physically connected.

## Simple application

```c
#include <stdbool.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "kct_device_session.h"

void app_main(void)
{
    kct_device_session device = {0};

    // true also attempts to mount the YAML-configured microSD card.
    ESP_ERROR_CHECK(kct_device_session_initialize(&device, true));

    while(true) {
        // Put application behaviour here.
        vTaskDelay(pdMS_TO_TICKS(100u));
    }
}
```

`initialize()` prepares the touch and display controllers first. If optional
SD-card mounting fails, the touch and display remain usable. Check
`kct_device_session_get_storage_ready()` before accessing files.

When a card is unavailable, `device.storage_result` retains the original
ESP-IDF error. The optional `kct_device_session_get_last_error()` returns a
small, caller-owned record of the operation and underlying error. It does
not allocate an error string or write messages to the console.

## Main public functions

### `kct_device_session_initialize()`

Initialises the selected display/touch hardware and optionally tries to mount
the SD card. Requires a zero-initialised caller-owned session. An optional
missing card does not cause the display to fail.

### `kct_device_session_get_touch_points()`

Reads points into a caller-owned array. Polling is explicit. No thread, queue
or interrupt is enabled behind the application's back.

### `kct_device_session_set_background()`

Fills the complete display using its actual logical dimensions. For a fast
initial background, this avoids an extra application-side dimensions lookup.
It may take time on a large panel because transfers are synchronous.

### `kct_device_session_get_storage_ready()`

Reports whether the FAT filesystem is currently mounted. This is not a
physical card-insertion detector. If the microSD card is removed, subsequent
file operations may fail and must be handled by the application.

### `kct_device_session_get_last_error()`

Copies an operation code and underlying `esp_err_t` result into a supplied
structure. This is intended for a user-facing diagnostic message or a serial
log. The last lifecycle operation may succeed after an earlier failure;
read the report when the failure happens.

### `kct_device_session_deinitialize()`

Releases resources in reverse order: SD card, then touch and display. It
refuses to drop the display and its buses while an SD stream prevents the
card from unmounting. Close all streams and retry if cleanup reports an error.
If display startup itself failed but still owns an I2C bus or other hardware,
this same function can retry releasing it. Do not reinitialise a session until
its previous cleanup succeeds. Do not call this inside the normal main loop.

## Advanced alternatives

`kct_touch_display_controller` accepts manual configurations when a bus is
shared with external hardware or a panel requires custom start-up details.
`kct_storage_controllers_initialize_with_configuration()` accepts explicit
pins and a borrowed SPI host. In both cases the application that created a
borrowed bus remains responsible for its lifetime.

## Memory and error behaviour

- The session is caller-owned and does not cache YAML configuration copies.
- SD-card streaming buffers are supplied by the application.
- The session stores only lifecycle flags and the latest small error record.
- A failed display startup can leave an owned bus pending release; the session
  retains cleanup responsibility even when the display is not ready.
- The display remains synchronous; large fills can block the calling task.
- An SD-card mount failure can leave an SPI host pending cleanup if even
  releasing the host failed. The session retains that resource state so
  deinitialisation can retry freeing it.
- Do not use the same session from several tasks without application-side
  synchronisation.

Use `framework_tests/component_memory_usage.zsh` and the existing memory
checkpoints to compare the final application's real allocation behaviour
on hardware.

## Safety limits

This convenience layer does not perform board identity proof, power
management, card-presence sensing or motor control. The protected CNC motion
API remains separate. Software end-stop checks cannot replace a physical
emergency stop. A successful SD-card write does not guarantee recovery after
sudden power loss on FAT media.

<!-- End of file. -->
