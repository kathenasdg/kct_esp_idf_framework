<!--
File: documentation/technical/kct_storage_controllers.md

Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.

License: GPL-3.0-or-later
-->

# KCT storage component

## Purpose

`kct_storage_controllers` provides a consistent, simple storage API for
applications.
Its first backend is `sdcard`, which mounts a microSD card through ESP-IDF's
SPI-mode SD-card driver and FAT filesystem. The separate `usb` backend uses
ESP-IDF's native USB Host and Mass Storage Class drivers to mount compatible
USB flash drives automatically, without enlarging SD-card runtime objects.

The normal application sequence is:

1. Initialise storage from the MCU-board YAML.
2. Write, read or update files using the `set()` and `get()` functions.
3. Deinitialise when storage is no longer required.

No application code needs to repeat the SD-card pin assignments.

## Select the hardware

The storage component uses the generated **MCU controller-board** YAML,
not the display-controller YAML. The Guition profile supplies these pins:

| Signal | ESP32-S3 GPIO | YAML entry |
| --- | ---: | --- |
| Chip select | 10 | `fixed_gpio.sd_card_chip_select` |
| MOSI / command | 11 | `fixed_gpio.sd_card_command` |
| SPI clock | 12 | `fixed_gpio.sd_card_clock` |
| MISO / data zero | 13 | `fixed_gpio.sd_card_data_zero` |

The values are compiled from the YAML into immutable configuration data.
Profiles without all four pins return `ESP_ERR_NOT_SUPPORTED`.

Build a Guition application with the selected MCU-board profile:

```sh
idf.py set-target esp32s3
idf.py -DKCT_MCU_CONTROLLER_BOARDS_DEVICE=guition_jc4827w543c build
```

For the combined display/touch/storage application, select the display
profile too:

```sh
idf.py -DKCT_DEVICE_CONFIGURATION_DEVICE=guition_jc4827w543c \
    -DKCT_MCU_CONTROLLER_BOARDS_DEVICE=guition_jc4827w543c build
```

The example projects default to the Guition MCU-board profile unless
another board is explicitly selected. This default is **not** proof of the
physical board identity. Wiring must match the selected profile.

## Minimal application

```c
#include "kct_storage_controllers.h"

void app_main(void)
{
    kct_storage_controllers storage = {0};
    esp_err_t result = kct_storage_controllers_initialize(&storage);

    if(result != ESP_OK) {
        return;
    }

    char text[96] = {0};

    result = kct_storage_controllers_set(&storage, "hello.txt", "Hello!\n");

    if(result == ESP_OK) {
        result = kct_storage_controllers_get(&storage, "hello.txt", text,
            sizeof(text));
    }

    kct_storage_controllers_deinitialize(&storage);
}
```

A complete example with serial output is in the
[SD-card test](../../userland_test_applications/sdcard_test/).
For a touchscreen and storage together, see the
combined `display_touch_and_sdcard_controller_test` application listed in
the [test applications guide](../../userland_test_applications/readme.md).

## Public API

`kct_storage_controllers.h` supplies the simple application-facing interface.

| Function | Description |
| --- | --- |
| `kct_storage_controllers_initialize()` | Mount using the selected board profile |
| `kct_storage_controllers_initialize_with_configuration()` | Mount using explicit pins |
| `kct_storage_controllers_set()` | Write or replace a text file |
| `kct_storage_controllers_get()` | Read a complete text file |
| `kct_storage_controllers_get_mount_point()` | Get the borrowed mount path |
| `kct_storage_controllers_deinitialize()` | Unmount and release the owned bus |

`kct_storage_controllers_sdcard.h` supplies the lower-level SD-card backend
with matching
`initialize()`, `initialize_from_build_profile()`, `set()`, `get()` and
`deinitialize()` functions. Advanced applications may construct a
`kct_storage_controllers_sdcard_configuration` and select their own SPI host
and GPIOs.

All storage objects are caller-owned. The implementation does not retain
large SD-card sector buffers or copy the generated board profile into RAM.
The ESP-IDF filesystem allocates its own internal resources while mounted.

## SPI buses and hardware compatibility

On the Guition ESP32-S3, the display QSPI driver uses **SPI2**.
The board YAML selects **SPI3** for the SD card through
`storage.sd_card_spi_host: spi3`. Both the SPI controller and the four SD-card
GPIOs come from that board profile; the driver does not infer a controller
from the number of SPI peripherals or reinitialise the display's SPI bus.

Set `storage.sd_card_spi_host` to `spi2`, `spi3` or `none` in an MCU-board
profile. `none` means no SD-card bus is configured, and all four SD-card GPIOs
must then be unassigned. A configured bus requires all four signal pins.
When the selected chip does not provide that SPI controller, mounting returns
`ESP_ERR_NOT_SUPPORTED` before starting the bus. The manual configuration API
starts with SPI2 as an explicit default, which an application may override.
When another component owns the chosen bus, mounting fails unless the
application deliberately uses the borrowed-bus configuration.

The selected pinout is based on the existing KCT Guition YAML. Some
third-party Guition pin tables reverse the SD MOSI and MISO labels, so check
the physical board revision if the card fails to initialise.

## FAT filesystem and data safety

The card must contain a supported FAT filesystem, typically FAT32.
The driver calls `esp_vfs_fat_sdspi_mount()` and registers it at `/sdcard`.

**The driver never formats an SD card on mount failure.** This protects
existing data when the card is missing, uses an unsupported filesystem or
has a wiring problem. Writing `hello.txt` deliberately replaces any older
file with that name; use a test card when evaluating the example.

Simple filenames, such as `hello.txt`, are accepted. Paths containing `/`,
relative parent traversal or spaces are rejected. File reads require enough
caller-supplied buffer space, including the terminating NUL byte.

The card and filesystem must be unmounted before powering down or removing
storage. If unmounting fails, the driver retains SPI ownership for a retry.

## Optional staged writes

`kct_storage_controllers_set_durable()` stages a file, flushes its contents,
and attempts to publish it using filesystem rename. This is a best-effort
improvement over a truncating write, not a guarantee against power loss.
When the FAT configuration refuses replacement of an existing file, it
returns an error and preserves the older file.

## Transfer size checks

SD-card and USB text operations accept up to **64 KiB** of text at a time.
A text read also needs one extra byte for the ending NUL character. A
larger request returns `ESP_ERR_INVALID_SIZE`; an oversized write is rejected
before the destination file is opened, so its previous contents stay intact.
A buffer that is too small for an existing file also produces this error,
without returning partial text.

SD-card binary streams accept up to **64 KiB per read or write call**. A
larger request is refused before file access. You can still transfer files
of any practical size by making several smaller calls. A zero-byte stream
operation remains valid and a zero-byte read can mean end of file.

The constants `KCT_STORAGE_CONTROLLERS_MAX_TEXT_BYTES` and
`KCT_STORAGE_CONTROLLERS_MAX_STREAM_BYTES` are declared in
`kct_storage_controllers_transfer_limits.h`. The limits apply to each call,
not to the size of the storage device. Flash settings keep their separate
128-byte limit and also report `ESP_ERR_INVALID_SIZE` for oversized writes.

## Limitations

- This first backend supports text files on FAT-formatted SPI microSD cards.
- The driver owns its SPI bus and does not attach to someone else's bus.
- One storage object must not be shared concurrently without application
  synchronisation.
- Native ESP-IDF hardware builds and physical card read/write tests are
  required to verify behaviour and throughput on the target board.

## References

| Official ESP-IDF documentation |
| --- |
| [SD SPI host](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/peripherals/sdspi_host.html) |
| [FAT filesystem](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-reference/storage/fatfs.html) |

## Optional binary streaming

The simple `set()` and `get()` functions remain the default way to work with
small text files. For longer logs or binary data, use a caller-owned
`kct_storage_controllers_stream` and the following steps:

1. Call `kct_storage_controllers_stream_open()` with read, write or append
   mode. Write mode truncates an existing file.
2. Transfer caller-owned bytes with `stream_read()` or `stream_write()`.
   A successful zero-byte read indicates end of file.
3. Call `kct_storage_controllers_stream_close()` and check its result.
4. Deinitialise the SD card only after all streams are closed.

The driver counts both open streams and short-lived text operations. It
refuses to unmount while any of them still use the FAT filesystem, returning
`ESP_ERR_INVALID_STATE`. Close the streams or finish the operation, then retry.
There is no background thread or permanently reserved data buffer. Different
file operations are protected from simultaneous unmounting; application code
must still coordinate writes to the same filename and access to one stream.

## Using an existing SPI host

A manually supplied `kct_storage_controllers_sdcard_configuration` may set
`borrow_spi_bus = true`. In that mode, the application must have already
initialised the selected SPI host with matching SD-card pins. The storage
driver mounts its own SD device but never initialises or frees the host.
When this setting is false, the storage component owns its separate host.

The mount-state getter reports whether the FAT volume is mounted. It does not
measure card insertion, detect write protection, or guarantee media is still
present. A missing or removed card must be handled through operation errors.

## USB OTG mass-storage backend

USB drive support is in `kct_storage_controllers_usb.h`. It is deliberately
separate from the `kct_storage_controllers` SD-card object, so simple SD-card
applications do not reserve extra runtime memory for USB.

It supports one connected USB Mass Storage Class drive using the BOT/SCSI
transport supported by Espressif's MSC Host component. A USB drive can be
inserted before or after initialisation. A single background worker handles
USB host events, drive connection/removal, FAT mounting and cleanup.

The ESP-IDF Component Manager downloads the official `espressif/usb_host_msc`
dependency on supported USB OTG targets. Targets without native USB OTG
compile a small backend returning `ESP_ERR_NOT_SUPPORTED` rather than
claiming they can use USB Host.

### Minimal USB application

```c
#include "kct_storage_controllers_usb.h"

void app_main(void)
{
    kct_storage_controllers_usb storage = {0};

    if(kct_storage_controllers_usb_initialize(&storage) != ESP_OK) {
        return;
    }

    // In the normal application loop, check for a mounted drive.
    if(kct_storage_controllers_usb_get_status(&storage) ==
        KCT_STORAGE_CONTROLLERS_USB_MOUNTED) {
        kct_storage_controllers_usb_set(&storage, "hello.txt", "Hello!\n");
    }
}
```

`userland_test_applications/usb_storage_test` demonstrates connecting, writing,
reading, printing and reconnecting in an ordinary application loop.

### USB interface summary

| Function | Purpose |
| --- | --- |
| `kct_storage_controllers_usb_initialize()` | Start USB host detection |
| `kct_storage_controllers_usb_get_status()` | Check waiting/mounted/error |
| `kct_storage_controllers_usb_set()` | Write hello.txt or another file |
| `kct_storage_controllers_usb_get()` | Read a complete text file |
| `kct_storage_controllers_usb_get_last_error()` | Diagnose a mount failure |
| `kct_storage_controllers_usb_deinitialize()` | Stop USB and unmount |

The driver never formats media when mounting fails. It only accepts simple
filenames and uses the existing caller-supplied read buffer convention.
Unmounting is serialised with file I/O, and shutdown waits for active API
calls to finish before it releases locks. If an uninstall fails or times out,
call `kct_storage_controllers_usb_deinitialize()` again on the same object.
It keeps the worker and owned handles until cleanup succeeds. Do not reuse or
free the storage object after an unsuccessful shutdown. After shutdown starts,
new file requests are rejected until it finishes; another USB service may not
be started on the same host meanwhile.

Unexpected removal can still make
an in-progress file operation fail or corrupt a filesystem; a successful
mount does not guarantee the drive will remain connected.

USB MSC volumes are mounted at `/usb` by default; they are independent of
the SD-card mount at `/sdcard`. When mounting SD and USB concurrently,
ensure that ESP-IDF's `CONFIG_FATFS_VOLUME_COUNT` reserves at least two
filesystem volumes. On a single USB Host controller, only one KCT USB
storage instance should be initialised at a time. Only the first
drive is mounted per USB backend object. Other USB device classes (serial
adapters, keyboards and network devices) are **not** mounted as storage.

### Hardware requirements and limitations

An ESP32-S2, ESP32-S3 or ESP32-P4 chip can support native USB Host. The
actual board must additionally expose the **USB OTG** D+/D- connections and
provide a safe, current-limited **5 V VBUS supply** to the flash drive.
The storage driver does not enable an unknown power-control GPIO or
supply VBUS itself. Do not connect a flash drive until the board's USB Host
power circuit has been verified against its schematic.

The GUITION JC4827W543C's native USB signal assignments alone do **not**
confirm that its connector supports powered USB Host operation. Its host
power circuit has not been independently verified.

ESP32-S3 USB-Serial-JTAG and USB OTG can contend for the same native USB
physical interface. You may need a UART-to-serial adaptor to view the
example's log output while the board operates as a USB Host.

A mounted FAT volume cannot survive disconnection. The worker unmounts on
removal and mounts a newly connected drive. Close any application-owned
file handles before removing media. Do not remove storage while writing.
The driver owns its USB Host stack; it cannot safely coexist with another
application module that has already installed and owns that same stack.

USB Host introduces task stack and driver heap overhead. The USB backend
is optional and does not change the SD-card runtime object size. A full
hardware test is required to establish memory and timing on the board.

## Optional small settings in internal flash

The new `kct_storage_controllers_settings_save()` and
`kct_storage_controllers_settings_load()` functions store up to 128 bytes in
the usual ESP-IDF NVS flash area. Provide a short namespace name; the
framework keeps two checked copies, so a failed new write leaves the last
valid copy available where possible. An application must avoid simultaneous
writes to the same namespace. Settings should not be used as a large file
store or written continuously in a fast loop.

Do not erase NVS automatically when an operation fails. A missing or damaged
record returns an error for the application to handle. Sudden power-cut
behaviour must still be tested on the actual hardware.

## USB cleanup progress

The USB service now offers `kct_storage_controllers_usb_get_lifecycle()`
and `kct_storage_controllers_usb_get_cleanup_error()`. Use these to distinguish
normal operation from stopping or waiting to retry cleanup. A failed shutdown
keeps ownership of its resources; call deinitialise again after the cause
has been addressed.
<!-- End of file. -->
