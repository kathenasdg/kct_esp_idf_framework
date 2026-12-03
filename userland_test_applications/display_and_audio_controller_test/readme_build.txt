#
# File: readme_build.txt
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
#

KCT DISPLAY AND AUDIO CONTROLLER TEST - BUILD OPTIONS
=====================================================

Purpose
-------
This application draws three horizontal bands (red, green and blue) on the
selected display, plays built-in WAV, MP3 and Ogg Vorbis chimes through
I2S, and keeps the bands visible. The recordings play once after each reset.

All three recordings are embedded in firmware. No SD card, file system or
external sound file is needed to run the demonstration.

Hardware and profiles
---------------------
Both profiles default to generic. The commands below explicitly select
the Guition JC4827W543C and its ESP32-S3 target. The display profile selects the display
controller, screen connections and I2S speaker wiring.

The standard Guition profile uses these speaker connections:

  I2S bit clock (BCLK): GPIO 42
  I2S word select (WS): GPIO 2
  I2S audio output (DOUT): GPIO 41

Do not use these pin assignments for a different board without checking
its wiring. A different profile must declare working display connections
and enabled I2S audio output, with settings matching the recordings.
Generic profiles do not automatically provide usable hardware pins.

Build and flash
---------------
Activate ESP-IDF (6.1 or another compatible version), then run these
commands from this example directory. The initial configure downloads the
pinned Espressif esp_audio_codec 2.6.2 dependency from the component
registry, so an internet connection is needed on the first build:

  idf.py set-target esp32s3
  idf.py -DKCT_DEVICE_CONFIGURATION_DEVICE=guition_jc4827w543c \
      -DKCT_MCU_CONTROLLER_BOARDS_DEVICE=guition_jc4827w543c build
  idf.py -p PORT flash monitor

Replace PORT with the serial port used by your board. The ESP-IDF target,
selected profiles and connected hardware must agree. The set-target step
is normally needed only when setting up a new build directory.

To choose the Guition profiles explicitly, build with:

  idf.py -DKCT_DEVICE_CONFIGURATION_DEVICE=guition_jc4827w543c \
      -DKCT_MCU_CONTROLLER_BOARDS_DEVICE=guition_jc4827w543c build

The profile names are CMake settings. The display YAML is stored at:

  ../../components/kct_device_configuration/devices/display_controllers/
      guition_jc4827w543c.yaml

The MCU-board YAML is stored at:

  ../../components/kct_device_configuration/devices/mcu_controller_boards/
      guition_jc4827w543c.yaml

Build modes
-----------
Debug is the default for a fresh build. Select Release with:

  idf.py -DKCT_BUILD_TYPE=release build

Select Debug again with:

  idf.py -DKCT_BUILD_TYPE=debug build

The chosen mode is remembered in the build directory. For separate Debug
and Release build folders, see:

  ../../documentation/technical/kct_build_configuration.md

Audio files and formats
-----------------------
The application embeds three recordings using CMake EMBED_FILES:

  main/test_chime.wav   uncompressed PCM WAV
  main/test_chime.mp3   MPEG Layer III (MP3)
  main/test_chime.ogg   Ogg Vorbis (not a renamed MP3 file)

All recordings use the same short two-note chime and decode to:

  Sample rate: 44100 samples per second (44.1 kHz)
  Sample size: 16 bits
  Channels: 2 (stereo I2S slots)

The compressed-audio reader now starts with a 16 KiB input buffer and
expands it only for unusually large frames. The application stages four
4 KiB decoded PCM blocks before handing them to the I2S writer task.

The audio controller uses a deeper I2S DMA queue to tolerate brief CPU
stalls while MP3 and Ogg frames are decoded. If playback still crackles,
compare the uncompressed WAV with MP3/Ogg, check the amplifier supply and
watch for I2S write errors or other long-running tasks.

The Guition device YAML uses these same audio settings. The WAV reader
handles uncompressed PCM. The MP3 and Ogg files are decoded to signed PCM
using the Espressif esp_audio_codec library. All three paths reject a
sample-rate, channel-count or sample-width mismatch; they do not resample.

To substitute a sound, replace the corresponding file and rebuild and flash.
Keep the filenames unchanged for CMake's embedded-file linker symbols.
Use 44.1 kHz, 16-bit stereo PCM WAV, or MP3/Ogg Vorbis which decode to the
same format. An I2S amplifier may drive a single physical speaker even
though the bus uses two slots.

To play a compressed recording from an already mounted SD/USB file system,
call kct_audio_test_play_compressed_file(audio, path, format). Use the MP3
or OGG format enum, and first mount the required file system separately.
The example itself does not mount any external media. The compressed
stream is decoded in bounded chunks rather than loading the full file.

What to expect
--------------
On startup, the application initialises the display, fills the upper,
middle and lower thirds with red, green and blue, then plays WAV, MP3 and
Ogg Vorbis in turn. The serial monitor prints a message before each clip
and a completion message when the audio controller is shut down.
The picture remains on screen until the board is reset.

If display initialisation or drawing fails, the example prints an error
and stops. If audio initialisation or playback fails, it prints an error
and also shuts down the display. An unsupported audio configuration is
not silently skipped.

If the display works but the speaker is silent, check the audio pin
assignments, the board's speaker/amplifier connections and whether the
active audio profile enables output. The example does not offer volume
control. It is intended as a hardware check rather than a full media player.
The initial build requires access to Espressif's component registry; if
configuration fails, check your network and the component manager setup.

# End of file.
