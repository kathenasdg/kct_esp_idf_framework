<!--
File: documentation/technical/kct_waveshare_esp32_s3_touch_lcd_4b.md

Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.

License: GPL-3.0-or-later
-->

# Waveshare ESP32-S3-Touch-LCD-4B

This board contains a 480 × 480 ST7701S RGB display, GT911 touch panel,
TCA9554 eight-bit I2C I/O expander, ES8311 audio codec and an amplifier.
The MCU module has 16 MB flash and 8 MB PSRAM.

The display and MCU YAML selectors must both be
`waveshare_esp32_s3_touch_lcd_4b`. Mismatched named boards are rejected.
The display owns the RGB scanout, while the application owns the common
I2C bus and the shared TCA9554 object.

## Physical connections

| Service | Hardware connections |
| --- | --- |
| Common I2C | SDA GPIO47, SCL GPIO48, controller 0 |
| TCA9554 | I2C 0x20; EXIO0 CS, EXIO1 data, EXIO2 clock |
| Speaker amplifier | TCA9554 EXIO3, active high |
| GT911 reset/address | TCA9554 EXIO5 reset, EXIO6 interrupt |
| GT911 | I2C 0x14 after reset/address selection |
| RGB display | 480 × 480, 16-bit RGB565, 16 MHz pixel clock |
| Display backlight | GPIO4, active low |
| ES8311 codec | I2C 0x18, 48 kHz, 16-bit mono output |
| I2S to ES8311 | MCLK5, BCLK16, LRCK7, DOUT6 |

The RGB GPIO timing and sixteen RGB data pins are in
`kct_display_controllers_waveshare_4b.c`; do not substitute serial
expander line numbers for ESP32 GPIOs. The ES7210 microphone ADC uses a
separate driver and is not exposed by this playback-only implementation.

## Caller-owned startup and shutdown

Include the public headers:

```c
#include "driver/i2c_master.h"
#include "kct_audio_controllers_es8311.h"
#include "kct_display_controllers_waveshare_4b.h"
#include "kct_io_expanders_tca9554.h"
#include "kct_touch_controllers.h"
```

Create the shared I2C bus **once** using ESP-IDF's `i2c_new_master_bus()`
with `I2C_NUM_0`, SDA GPIO47 and SCL GPIO48. Create zero-initialised,
caller-owned runtime objects before using the selected profile:

```c
kct_io_expanders_tca9554 expander = {0};
kct_display_controllers display = {0};
kct_touch_controllers_profile_device touch = {0};
kct_audio_controllers_es8311 audio = {0};

ESP_ERROR_CHECK(kct_io_expanders_tca9554_initialize(
    &expander, bus_handle, 0x20u));
ESP_ERROR_CHECK(kct_display_controllers_waveshare_4b_initialize(
    &display, &expander));
ESP_ERROR_CHECK(kct_touch_controllers_profile_initialize_with_expander(
    &touch, bus_handle, &expander));
ESP_ERROR_CHECK(kct_audio_controllers_es8311_initialize_from_build_profile(
    &audio, bus_handle, &expander));
```

In this example, `bus_handle` is the handle returned by the application's
successful `i2c_new_master_bus()` call. Check each result and clean up
successfully acquired resources on application startup failure.

After use, stop producers and deinitialise in reverse order:

```c
ESP_ERROR_CHECK(kct_audio_controllers_es8311_deinitialize(&audio));
ESP_ERROR_CHECK(kct_touch_controllers_profile_deinitialize(&touch));
ESP_ERROR_CHECK(kct_display_controllers_deinitialize(&display));
ESP_ERROR_CHECK(kct_io_expanders_tca9554_deinitialize(&expander));
ESP_ERROR_CHECK(i2c_del_master_bus(bus_handle));
```

Do not deinitialise the expander or shared bus before all clients stop.
Do not call `kct_touch_controllers_profile_initialize()` or the generic
display one-call startup on this board: its touch reset, RGB panel serial
setup and amplifier require coordinated access to the shared expander.

The ES8311 DAC is powered with the speaker disabled and only enables the
amplifier after successful I2S and codec initialisation. Its `set_volume()`
API uses an explicit integer percentage from 0 through 100. Sample
streaming uses caller-provided signed, 16-bit mono PCM; the API does not
retain the caller's sample buffer.

## Verification status

The host tests verify the generated board profile, invalid wiring
rejection, TCA9554 bit preservation, ST7701S setup values, codec I2C
startup and amplifier shutdown on failure. Final RGB signals, GT911
timing, sound quality, clock accuracy and current draw require testing
on a physical Waveshare board with the intended ESP-IDF toolchain.

Hardware reference:
[Waveshare ESP32-S3-Touch-LCD-4B](
https://docs.waveshare.com/ESP32-S3-Touch-LCD-4B).

<!-- End of file. -->
