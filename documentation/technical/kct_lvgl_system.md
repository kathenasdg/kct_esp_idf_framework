<!--
File: kct_lvgl_system.md

Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.

License: GPL-3.0-or-later
-->

# LVGL 9 graphics

`kct_lvgl_system` makes it easier to add buttons, labels, menus and other LVGL 9
graphics to existing KCT display controllers. It uses the display controller
that
was selected in the framework's device configuration.

This component needs LVGL version 9. ESP-IDF Component Manager gets LVGL
when an application uses `kct_lvgl_system`. An internet connection may be needed
for the first build. The framework does not bundle a copy of LVGL.

## Try the STOP button

The easiest way to try the component is the
[STOP button test](../../userland_test_applications/lvgl_stop_button_test/).
It starts the Guition JC4827W543C display and touch controller using the
selected YAML profiles. A green **STOP** button changes to red **STOPPED**
when pressed. The colour remains red after release.

**Important:** This is a screen demonstration, not a real emergency stop.
It cannot stop a motor or disconnect power.

From the test application directory, build and flash as normal:

```sh
idf.py set-target esp32s3
idf.py build
idf.py -p PORT flash monitor
```

Replace `PORT` with the serial port for the board.

### Main task stack

LVGL renders graphics from the task that calls `kct_lvgl_system_process()`.
The STOP button example uses `app_main()`, so its `sdkconfig.defaults` sets
`CONFIG_ESP_MAIN_TASK_STACK_SIZE=16384`. This gives LVGL more room for
its drawing functions. It is a starting value, not a proven minimum for
every screen or collection of widgets.

If the application already has a `sdkconfig` file, its settings override
`sdkconfig.defaults`. The example checks the actual stack size during CMake
configuration and reports how to correct it. Use `idf.py menuconfig` and
increase **ESP System Settings > Main task stack size** if needed. The same
applies to a saved `sdkconfig.release` in Release mode.

The test reports drawing time and minimum unused stack after drawing and
again after pressing STOP. ESP-IDF reports the free stack in bytes. If
less than 2048 bytes remain, increase the stack size and test again. Other LVGL
applications must size the stack of whichever task runs LVGL; changing the
main task size does not help if LVGL runs in a different task.

## Try the GUI Overkill showcase

The [GUI Overkill test](../../userland_test_applications/lvgl_gui_overkill/)
has three pages of interactive controls: buttons, progress, sliders, a
dropdown, a switch, a roller, a rotary dial, checkboxes, radio choices and
scrolling.

Its **DRAW FPS** value counts refresh cycles that really drew pixels and
finished sending them to the display. It is not the screen's physical
refresh rate, and may show zero when nothing is moving. A simulated
progress animation provides a repeatable drawing workload. All controls
are demonstrations only and do not operate external equipment.

The showcase uses a larger 24576-byte main task stack guard than the STOP
button test. See its `readme_build.txt` for build and usage instructions.

## Try the Colorworks rocket animation

The [Colorworks test](../../userland_test_applications/lvgl_colorworks/)
shows groups of 2, 4, 6 and 8 multicoloured rockets in turn, with a new
group every two seconds. Rockets rise from the screen's lower edge,
explode and fade. The top-right **FPS** label measures completed LVGL
refreshes with actual drawing work, not the physical LCD refresh rate.

It uses a fixed object pool and the same 24576-byte main task stack
requirement as GUI Overkill. Build commands and hardware requirements are
in the [Colorworks project](../../userland_test_applications/lvgl_colorworks/).
See its `readme_build.txt` for the build commands.
The application draws without requiring touch input.

## Use graphics in your application

First start a combined touch/display controller, then initialise LVGL:

```c
static kct_device_session device = {0};
static kct_lvgl_system graphics = {0};

esp_err_t result = kct_device_session_initialize(&device, false);
if(result == ESP_OK) {
    result = kct_lvgl_system_initialize_touch_display(
        &graphics, &device.touch_display);
}
```

Create a button with one function:

```c
lv_obj_t *button = kct_lvgl_system_create_button(&graphics, "Hello", 180, 80);
kct_lvgl_system_set_button_colour(button, 0x008844u);
```

You can also use LVGL's own version 9 widgets and event functions. The KCT
component does not prevent access to the normal LVGL API.

In your application task, call `kct_lvgl_system_process()` repeatedly. It reads
touch events, draws any changed areas and suggests a short delay:

```c
while(true) {
    uint32_t delay_milliseconds = 10;
    esp_err_t result = kct_lvgl_system_process(&graphics, &delay_milliseconds);
    if(result != ESP_OK) {
        break;
    }
    vTaskDelay(pdMS_TO_TICKS(delay_milliseconds));
}
```

When you are finished, call `kct_lvgl_system_deinitialize()` before stopping the
KCT touch/display controller. This releases its drawing memory and LVGL
registrations, but leaves the actual display under the application's control.

## Optional reduced touch polling

On a supported GT911 touchscreen, you may reduce I2C reads when nobody is
touching the screen. Call the following after starting the graphics system:

```c
kct_lvgl_system_set_touch_interrupt_aware(&graphics, true, 100u);
```

This checks the touch interrupt pin while idle and still checks the I2C bus
every 100 milliseconds. While a finger is touching the screen, regular reads
continue so that release is detected. Other touch controllers return
`ESP_ERR_NOT_SUPPORTED`. Leave this option off until you have checked the
interrupt signal's polarity on your actual board. The normal polling method
remains the default.

## Screens without touch

Start your display through `kct_display_controllers`, then use
`kct_lvgl_system_initialize_display(&graphics, &display)`. You can still display
labels and other graphics. No touch driver is registered.

## Drawing memory and performance

The component uses a small part of the screen as its RGB565 drawing buffer,
not a full-screen image. By default, the row count is calculated from the
actual display width, targeting approximately 32 KiB. A 480-pixel-wide
screen starts with 34 rows (32,640 bytes). Passing zero as `buffer_rows` to
`kct_lvgl_system_initialize()` selects this automatic sizing. A nonzero
request of one to 128 rows selects a specific initial height. Both cases
are limited to the panel height. The allocator prefers PSRAM, falls back
to ordinary RAM and halves the buffer height if an allocation fails.
Larger buffers reduce drawing strips per update, but require more memory.

The display controller receives rectangular RGB565 images, rather than one
pixel at a time. QSPI uses two reusable DMA buffers by default and queues
larger transfers to reduce repeated allocation and waiting. It tries smaller
buffers if memory is limited, and uses the original single-buffer path if
both reusable buffers cannot be reserved. No application changes are needed.

The 512-byte caller-supplied QSPI scratch-buffer API still works. Selecting
that buffer uses the original synchronous transfer path. The display owns
its automatic DMA buffers until it is closed, not just while LVGL is active.
Each drawing area remains one continuous chip-select transfer. RGB panels
copy the image into their own framebuffer.

The STOP button example uses flat corners and no shadow. This avoids extra
software drawing when it changes colour. Small areas can still be visible
as they update, because the screen is not synchronised to a full framebuffer.

An application should use one graphics task. Do not call LVGL at the same
time from several tasks. No graphics worker task is created automatically.
Only one `kct_lvgl_system` instance can be active at a time.

If a display or touch transfer fails, `kct_lvgl_system_process()` returns that
error. Stop using the graphics interface and deinitialise it before retrying.
A screen with changed rotation must be reinitialised to update its size.

## Hardware support

The graphics bridge uses the existing KCT display drawing and touch APIs.
Its output is RGB565, and the selected controller converts pixels to the
correct display transport. Display models and touch controllers still need
verified wiring and supported profiles.

Test colour, touch orientation, memory use and redraw performance on
your actual display before relying on the application. Host tests cannot
confirm screen timing or physical wiring.

<!-- End of file. -->

## Timer-driven owner scheduling

Applications with their own event producers can use `kct_lvgl_system_process_deadline()`
and `kct_lvgl_system_event_wait()` instead of polling every 20 ms. Initialize a caller-owned
`kct_lvgl_system_event` from `kct_lvgl_system_events.h`. The owner drains application queues,
processes LVGL, and waits for the returned delay or a shorter application deadline. Other tasks
publish their data first and then call `kct_lvgl_system_event_signal()`. Signals coalesce and a
signal before the wait is retained. The event is task-context only; it does not install a GPIO
interrupt or call LVGL from another task. Stop all producers before deleting the event.

The timer deadline is capped at 1000 ms on touchless displays and 20 ms with touch. LVGL's own
refresh and input timers may require earlier wakeups. The original process API is unchanged.
Native DMA completion and the existing worker fallback retain their original ownership rules.
