///
/// @file kct_storage_controllers_sdcard.h
///
/// @brief Public SPI microSD card driver and FAT filesystem operations.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once

#include <stdbool.h>
#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_err.h"
#include "sdmmc_cmd.h"

/// @brief Physical SD-card SPI connections and filesystem mount settings.
/// @details The mount point is borrowed, not copied. It must remain valid
/// until the corresponding card has been deinitialised.
typedef struct {
    const char *mount_point; ///< Absolute filesystem path, normally /sdcard.
    spi_host_device_t host_id; ///< SPI controller reserved for this card.
    gpio_num_t chip_select_gpio_number; ///< SD-card chip select (DAT3).
    gpio_num_t clock_gpio_number; ///< SPI clock (CLK).
    gpio_num_t mosi_gpio_number; ///< Controller output / card command (CMD).
    gpio_num_t miso_gpio_number; ///< Controller input / card data zero (DAT0).
    uint8_t maximum_open_files; ///< Maximum simultaneously opened files.
    /// @brief Use an already initialised SPI host; never free it.
    bool borrow_spi_bus;
} kct_storage_controllers_sdcard_configuration;

/// @brief Tracks a mounted SD card and only the SPI bus it owns.
/// @details Caller-owned storage. No full sector buffer is retained here.
typedef struct {
    sdmmc_card_t *card; ///< Card allocated by ESP-IDF's mount function.
    const char *mount_point; ///< Borrowed mount-point string.
    spi_host_device_t host_id; ///< SPI bus used for this card.
    _Atomic size_t open_streams; ///< Streams keeping the mount alive.
    _Atomic unsigned int active_operations; ///< Current FAT API calls.
    _Atomic bool closing; ///< Refuse operations during unmount.
    bool bus_owned; ///< This driver initialised the bus.
    bool mounted; ///< The FAT filesystem is available.
} kct_storage_controllers_sdcard;

/// @brief Initialise safe defaults for an explicitly configured SD card.
/// @details GPIO_NUM_NC is used for every unconfigured signal. SPI2 is the
/// explicit initial default, not an inference from the target's SPI count.
/// Applications may override it; the board-profile path instead uses the
/// host declared in storage.sd_card_spi_host. No media is formatted or mounted.
/// @param configuration Caller-owned output configuration.
/// @return ESP_OK or ESP_ERR_INVALID_ARG.
esp_err_t kct_storage_controllers_sdcard_get_default_configuration(
    kct_storage_controllers_sdcard_configuration *configuration);

/// @brief Mount the SD card using explicit connections and bus ownership.
/// @details By default the driver initialises and owns its SPI bus. When
/// borrow_spi_bus is true, the application must first initialise that host
/// with matching pins and keep it alive until the SD card is unmounted.
/// The driver never frees a borrowed SPI bus, even when mounting fails.
/// Mount failure frees only a bus that this instance initialised.
/// Formatting a failed filesystem is never permitted automatically.
/// @param storage Zero-initialised caller-owned SD card instance.
/// @param configuration SPI pins and mount options.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
esp_err_t kct_storage_controllers_sdcard_initialize(
    kct_storage_controllers_sdcard *storage,
    const kct_storage_controllers_sdcard_configuration *configuration);

/// @brief Initialise an SD card from the selected MCU-board YAML profile.
/// @details The fixed_gpio.sd_card_* entries provide all four GPIOs,
/// while storage.sd_card_spi_host explicitly selects spi2 or spi3.
/// Missing wiring, host selection or hardware capability is rejected.
/// @param storage Zero-initialised caller-owned SD card instance.
/// @return ESP_OK on success or an ESP-IDF error code on failure.
esp_err_t kct_storage_controllers_sdcard_initialize_from_build_profile(
    kct_storage_controllers_sdcard *storage);

/// @brief Unmount a card before releasing its SPI bus.
/// @param storage Previously mounted card instance.
/// @details Concurrent file operations are protected from unmounting; if
/// any are active, this call returns ESP_ERR_INVALID_STATE without unmounting.
/// Keep the instance alive and retry after closing all open file streams.
/// @return ESP_OK or the first cleanup error.
esp_err_t kct_storage_controllers_sdcard_deinitialize(
    kct_storage_controllers_sdcard *storage);

/// @brief Write at most 64 KiB of text and close the file.
/// @details Oversized text is rejected before replacing a file. Filenames
/// must be simple
/// relative names without directory separators, dots-only paths or spaces.
/// @param storage Mounted card.
/// @param filename Relative filename such as hello.txt.
/// @param contents NUL-terminated text to write.
/// @return ESP_OK on success or an error code.
esp_err_t kct_storage_controllers_sdcard_set(
    const kct_storage_controllers_sdcard *storage,
    const char *filename,
    const char *contents);

/// @brief Safely stage up to 64 KiB of text before publication.
/// @details Never truncates the existing destination before the staged write
/// succeeds. FAT rename may refuse replacement depending on sdkconfig;
/// failure leaves the original intact, rather than removing it.
/// @warning FAT/SD media cannot guarantee atomicity under sudden power loss.
/// Concurrent calls for the same filename are unsupported.
/// Calls for different files and unmounting are guarded by the driver.
esp_err_t kct_storage_controllers_sdcard_set_durable(
    const kct_storage_controllers_sdcard *storage,
    const char *filename,
    const char *contents);

/// @brief Read a text file into a caller-owned, NUL-terminated buffer.
/// @details Maximum text is 64 KiB plus one ending NUL byte. Returns
/// ESP_ERR_INVALID_SIZE instead of silently truncating.
/// @param storage Mounted card.
/// @param filename Relative filename such as hello.txt.
/// @param contents Output buffer including room for the final NUL.
/// @param capacity Size of contents in bytes.
/// @return ESP_OK or an error code, including ESP_ERR_NOT_FOUND.
esp_err_t kct_storage_controllers_sdcard_get(
    const kct_storage_controllers_sdcard *storage,
    const char *filename,
    char *contents,
    size_t capacity);

/// @brief Obtain the borrowed path of a successfully mounted card.
/// @return Mount path, or NULL when the card is not mounted.
const char *kct_storage_controllers_sdcard_get_mount_point(
    const kct_storage_controllers_sdcard *storage);

/// @brief Filesystem mount state, not a physical card-presence sensor.
typedef enum {
    KCT_STORAGE_CONTROLLERS_SDCARD_UNMOUNTED = 0,
    KCT_STORAGE_CONTROLLERS_SDCARD_MOUNTED
} kct_storage_controllers_sdcard_status;

/// @brief Select a bounded file-stream operation.
typedef enum {
    KCT_STORAGE_CONTROLLERS_SDCARD_STREAM_READ = 0,
    KCT_STORAGE_CONTROLLERS_SDCARD_STREAM_WRITE,
    KCT_STORAGE_CONTROLLERS_SDCARD_STREAM_APPEND
} kct_storage_controllers_sdcard_stream_mode;

/// @brief Caller-owned file handle with no persistent transfer buffer.
/// @details A stream borrows the mounted card. The card counts open streams
/// and refuses unmounting until every stream has been closed. This avoids
/// leaving an open FILE referring to an unmounted FAT filesystem. Ordinary
/// text operations are counted too, including opening and closing streams.
/// @note Zero-initialise each handle, close it before reuse, and protect
/// calls with an application lock when accessed from multiple tasks.
typedef struct {
    FILE *file; ///< FAT-backed standard C file handle.
    kct_storage_controllers_sdcard *storage; ///< Borrowed mounted card.
    bool writable; ///< True for write and append operations.
} kct_storage_controllers_sdcard_stream;

/// @brief Report whether the FAT volume is currently mounted.
/// @warning Mounted does not prove the removable card is still inserted.
kct_storage_controllers_sdcard_status
kct_storage_controllers_sdcard_get_status(
    const kct_storage_controllers_sdcard *storage);

/// @brief Open a named binary or text stream on an already mounted card.
/// @details Use a simple relative filename, such as readings.bin.
/// @note A write-mode open replaces any existing file.
esp_err_t kct_storage_controllers_sdcard_stream_open(
    kct_storage_controllers_sdcard *storage,
    kct_storage_controllers_sdcard_stream *stream,
    const char *filename,
    kct_storage_controllers_sdcard_stream_mode mode);

/// @brief Read up to 64 KiB per call; zero bytes means end of file.
/// @param bytes_read Number of bytes returned, including a partial read.
esp_err_t kct_storage_controllers_sdcard_stream_read(
    kct_storage_controllers_sdcard_stream *stream,
    uint8_t *data,
    size_t capacity,
    size_t *bytes_read);

/// @brief Write up to 64 KiB per call without allocating a buffer.
esp_err_t kct_storage_controllers_sdcard_stream_write(
    kct_storage_controllers_sdcard_stream *stream,
    const uint8_t *data,
    size_t length);

/// @brief Flush writes and close the owned file handle.
esp_err_t kct_storage_controllers_sdcard_stream_close(
    kct_storage_controllers_sdcard_stream *stream);

// End of file.
