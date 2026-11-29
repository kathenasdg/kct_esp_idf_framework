<!--
File: documentation/technical/kct_application_quick_start.md

Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.

License: GPL-3.0-or-later
-->

# KCT device application quick start

## Before you start

If you are new to ESP-IDF, follow
[Getting started](../getting_started.md) first. A working hardware profile
and a compatible board are required for the examples below.

## Goal

Configure the hardware once in the selected device YAML file. Application
source should describe **what the application does**, rather than copying GPIO
assignments, display settings or touch-controller setup out of that YAML.

The framework offers one-call profile-based initialisation for supported
display-only, touch-only and combined touch/display devices. The storage
component also mounts a YAML-selected microSD card with one call. The MCU-board
component also initialises itself from YAML. Motor and CNC hardware continues
to require explicitly verified, caller-supplied GPIO assignments.

## Select the hardware

From
`userland_test_applications/display_touch_and_sdcard_controller_test`,
build for the GUITION profile:

```sh
idf.py -DKCT_DEVICE_CONFIGURATION_DEVICE=guition_jc4827w543c \
    -DKCT_MCU_CONTROLLER_BOARDS_DEVICE=guition_jc4827w543c build
```

Where a controller-board profile is also needed, select it separately using
`-DKCT_MCU_CONTROLLER_BOARDS_DEVICE=guition_jc4827w543c`.
Build-time profile selection **does not** prove which physical board is
connected.

## Minimal touch/display application

```c
#include <stdbool.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "kct_touch_display_controller.h"

void app_main(void)
{
    kct_touch_display_controller device = {0};

    ESP_ERROR_CHECK(kct_touch_display_controller_initialize_from_build_profile(
        &device));

    while(true) {
        // Your application code goes here.
        vTaskDelay(pdMS_TO_TICKS(100u));
    }
}
```

The profile-based function creates and owns an I²C bus for touch, configures
the chosen touch controller, configures the display, clears it to black, then
enables the configured backlight. No heap allocation is introduced for the
application-owned composite object.

Use `kct_touch_display_controller_read_touch_points()`,
`kct_touch_display_controller_fill_rectangle()` and the other existing
application-facing operations in the loop.

## Minimal display-only application

```c
#include <stdbool.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "kct_display_controllers.h"

void app_main(void)
{
    kct_display_controllers display = {0};

    ESP_ERROR_CHECK(kct_display_controllers_initialize_from_build_profile(
        &display));

    while(true) {
        // Your application code goes here.
        vTaskDelay(pdMS_TO_TICKS(100u));
    }
}
```

## Lifecycle and limitations

- Initialise a zero-filled application-owned object once. Do not repeatedly
  initialise it inside the application loop.
- Use `kct_touch_display_controller_deinitialize()` or
  `kct_display_controllers_deinitialize()` when the application is finished
  with the device. For profile-based touch/display initialisation, teardown
  also releases the framework-owned I²C bus.
- The manual touch/display initialiser still takes a **caller-owned** I²C bus;
  its deinitialiser does not delete that bus.
- A generic or incomplete profile is rejected rather than being assigned
  undocumented pins or guessed defaults.
- Generic touch drivers that require callbacks, RGB panels with timing
  requirements, and custom display startup sequences must continue to use
  the explicit configuration API until those settings are covered by the
  YAML schema.
- Initialisation errors must be checked. A missing display or touch device
  is not automatically substituted by another driver.
- Use the lower-level APIs when a device needs explicit wiring or bus
  ownership. Do not modify returned configuration pointers, because they
  refer to read-only generated profile data.

## User application development

Most applications only need to declare their device, initialise it from the
selected profile, then write their behaviour inside the main loop. The
hardware configuration should be maintained in YAML, not duplicated in
`main.c`.

## Other minimal applications

The other examples follow the same pattern and use consistent lifecycle
functions. The touch-only profile has managed I²C ownership; MCU-board metadata
can be deinitialised without changing physical pins. Motor and CNC connections
are not in the YAML schema, so the safe configuration defaults intentionally
require explicitly verified GPIOs.

See [`kct_application_api.md`](kct_application_api.md) for all seven application
patterns, configuration getters and resource ownership.

## MicroSD card

The SD-card connection comes from the selected MCU-board YAML. To use the
Guition JC4827W543C SD card, select
`KCT_MCU_CONTROLLER_BOARDS_DEVICE=guition_jc4827w543c`.

```c
kct_storage_controllers storage = {0};

esp_err_t result = kct_storage_controllers_initialize(&storage);

if(result == ESP_OK) {
    kct_storage_controllers_set(&storage, "hello.txt", "Hello!\n");
    kct_storage_controllers_deinitialize(&storage);
}
```

See [the storage guide](kct_storage_controllers.md) for lifecycle and
data-safety details.

<!-- End of file. -->
