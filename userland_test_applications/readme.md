<!--
File: readme.md

Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.

License: GPL-3.0-or-later
-->

# Userland test applications

These are small, separate ESP-IDF projects for trying the framework on a
compatible ESP32 board. Start with **microcontroller_detection_test** if
you are new to the framework: it does not need a display or storage device.

All 14 applications have a `readme_build.txt` with hardware requirements
and build commands. Check the instructions before building on your board.

## Build and run an application

From the framework's top-level folder, for example:

```sh
cd userland_test_applications/microcontroller_detection_test
idf.py set-target esp32s3
idf.py build
idf.py -p PORT flash monitor
```

Replace `PORT` with your board's serial connection. The example target
`esp32s3` must match the actual chip. Build and flash each application
from its own folder, not from the framework's top-level folder.

Debug is the default for a new build. For a Release build, run:

```sh
idf.py -DKCT_BUILD_TYPE=release build
```

See [build configuration](../documentation/technical/kct_build_configuration.md)
for more options. An existing build folder can remember previous settings.

## Choose an application

| Application | What you can try | Hardware needed |
| --- | --- | --- |
| [microcontroller_detection_test](microcontroller_detection_test/) | Chip information and capabilities | Compatible ESP32 board |
| [mcu_controller_board_test](mcu_controller_board_test/) | Board profile and pin information | Supported board profile |
| [display_controller_test](display_controller_test/) | Red, green and blue screen bands | Supported display |
| [display_and_audio_controller_test](display_and_audio_controller_test/) | RGB bands and WAV, MP3 and Ogg Vorbis chimes | Display with configured I2S speaker |
| [touch_controller_test](touch_controller_test/) | Read touches and their positions | Supported touch controller |
| [display_touch_and_sdcard_controller_test](display_touch_and_sdcard_controller_test/) | Screen, touch and SD card together | Compatible display, touch and microSD card |
| [sdcard_test](sdcard_test/) | Save and read `hello.txt` | Wired microSD card |
| [usb_storage_test](usb_storage_test/) | Detect a USB drive and read/write a file | Supported USB Host wiring and power |
| [lvgl_stop_button_test](lvgl_stop_button_test/) | Green STOP button changes to red | Supported touchscreen, LVGL 9 |
| [lvgl_gui_overkill](lvgl_gui_overkill/) | Buttons, sliders, menus, scrolling and draw FPS | Supported touchscreen, LVGL 9 |
| [lvgl_colorworks](lvgl_colorworks/) | Colourful rocket salvos and completed-draw FPS | Supported display, LVGL 9; no touch required |
| [motion_control_test](motion_control_test/) | Two simulated wrist axes in 1.8° steps to ±30.6°, with SPEED and RESTART | LVGL touchscreen, no motors |
| [motor_driver_test](motor_driver_test/) | Motor-driver configuration checks | Verified motor hardware to enable it |
| [cnc_shield_test](cnc_shield_test/) | CNC shield configuration checks | Verified CNC hardware to enable it |

## Display and audio demonstration

`display_and_audio_controller_test` draws three horizontal RGB565 colour
bands, then plays three embedded recordings in order: uncompressed WAV, MP3
and Ogg Vorbis. The screen stays lit after playback. No SD card or external
audio file is needed. MP3 and Ogg Vorbis are decoded into PCM for I2S output.

The demonstration defaults to generic profiles. The Guition JC4827W543C
profiles provide an I2S speaker and a 480 by 272 display. With ESP-IDF activated:

```sh
cd userland_test_applications/display_and_audio_controller_test
idf.py set-target esp32s3
idf.py -DKCT_DEVICE_CONFIGURATION_DEVICE=guition_jc4827w543c \
    -DKCT_MCU_CONTROLLER_BOARDS_DEVICE=guition_jc4827w543c build
idf.py -p PORT flash monitor
```

Replace `PORT` with your board's serial connection. Start at a low
volume if using an external amplifier. On another board, select its
matching device and MCU-board profiles, and ensure its I2S output
accepts 44,100 Hz, 16-bit stereo PCM. If no suitable audio wiring is
declared, playback stops with an error rather than guessing GPIO pins.

**Display support policy:** The project supports screens of four inches or
larger. Some example applications also enforce a minimum pixel resolution,
such as 240 × 180. Screen size and pixel resolution are different measures;
check the specific example and panel configuration before building. Smaller
panels are outside the project's supported scope.

## LVGL Colorworks demonstration

`lvgl_colorworks` automatically launches **2, 4, 6 and 8** colourful
rockets in successive salvos, repeating this sequence every two seconds.
Rockets rise from the lower edge, explode near the top and fade. The rocket
count is shown in the top left, while the redraw FPS counter stays in the
top right. The rate counts completed LVGL refreshes that actually drew
pixels, not the physical display refresh rate.

The application defaults to generic profiles. Select the actual hardware.
It needs a supported display configuration but no touch input, storage or
speaker. After activating ESP-IDF 6.1, build and run with:

```sh
cd userland_test_applications/lvgl_colorworks
idf.py set-target esp32s3
idf.py -DKCT_DEVICE_CONFIGURATION_DEVICE=guition_jc4827w543c \
    -DKCT_MCU_CONTROLLER_BOARDS_DEVICE=guition_jc4827w543c build
idf.py -p PORT flash monitor
```

Replace `PORT` with your board's serial port. If you already have an
`sdkconfig` file, check that the main task stack is at least 24576 bytes.
The application reserves a fixed set of LVGL objects to avoid repeated
memory allocation during the animation. If the display is too small
(under 240 x 180), the application reports an error and stops.

## Select the right hardware

All applications default to two independent generic build-time profiles:
one for display and touch hardware, and one for the ESP32 controller board.
For the Guition JC4827W543C, for example:

```sh
idf.py -DKCT_DEVICE_CONFIGURATION_DEVICE=guition_jc4827w543c \
    -DKCT_MCU_CONTROLLER_BOARDS_DEVICE=guition_jc4827w543c build
```

Only use these settings with matching hardware. A profile cannot detect
what is actually connected. Generic profiles do not supply usable display,
touch, audio or SD wiring. Select the actual hardware before flashing.
See the application's `readme_build.txt` for examples.

See [profiles](../documentation/technical/kct_device_configuration.md)
for the available profiles and how to select them.

## Before testing

- **Storage:** The SD-card and USB tests may replace `hello.txt`. Use spare
  media and do not unplug a device during a write. USB Host mode also needs
  a board with suitable 5 V power for the attached drive.
- **Displays and touch:** Check the controller, pin assignments and board
  power before connecting the hardware.
- **LVGL:** The graphics tests may need a larger application task stack.
  Follow their individual build guides. The screen STOP button does not
  control a real emergency stop.
- **Motors and CNC:** These tests leave outputs safely unassigned or disabled
  by default. Do not enable actual hardware without checking wiring,
  current limits, travel limits and an independent emergency stop.
- **Motion control:** The supplied motion demonstration is simulated. It
  does not drive motors or provide whole-body balance control.

## Make your own application

Pick the closest project and adapt its `main/main.c`. For an integrated
touch display and SD card, try
`display_touch_and_sdcard_controller_test` project listed above.
For graphics controls, try [lvgl_gui_overkill](lvgl_gui_overkill/).

The [quick start](../documentation/technical/kct_application_quick_start.md)
explains how to create your own application. The
[application API guide](../documentation/technical/kct_application_api.md)
explains initialising, reading, writing and releasing devices.
<!-- End of file. -->
