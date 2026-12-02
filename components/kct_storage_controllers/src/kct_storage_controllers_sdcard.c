///
/// @file kct_storage_controllers_sdcard.c
///
/// @brief SPI-mode microSD FAT filesystem lifecycle and text file I/O.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "driver/sdspi_host.h"
#include "esp_vfs_fat.h"

#include "kct_storage_controllers_sdcard.h"
#include "kct_storage_controllers_transfer_limits.h"
#include "kct_device_configuration_mcu_controller_boards.h"

// The board schema stores ESP-IDF's SPI host indices without importing the
// SPI driver into every component that reads the generated MCU profile.
// Catch accidental ABI drift at compile time rather than selecting a wrong bus.
_Static_assert(KCT_MCU_CONTROLLER_BOARDS_SD_CARD_SPI_HOST_SPI2 ==
    (int)SPI2_HOST, "Board SPI host indices must match ESP-IDF");

/// @brief Keep filesystem paths on the stack with a known maximum length.
enum {
    KCT_STORAGE_CONTROLLERS_SDCARD_PATH_CAPACITY = 160,
    KCT_STORAGE_CONTROLLERS_SDCARD_DEFAULT_OPEN_FILES = 3
};

/// @brief The default path is read-only and has static lifetime.
static const char
    kct_storage_controllers_sdcard_default_mount_point[] = "/sdcard";

/// @brief Verify that a pin is present and is suitable for the selected role.
static bool kct_storage_controllers_sdcard_gpio_is_valid(
    gpio_num_t gpio, bool output)
{
    if(output) {
        return GPIO_IS_VALID_OUTPUT_GPIO(gpio);
    }

    return GPIO_IS_VALID_GPIO(gpio);
}

/// @brief Check that a mount path is absolute and contains no trailing slash.
static bool kct_storage_controllers_sdcard_mount_path_is_valid(const char *path)
{
    if(path == NULL || path[0] != '/' || path[1] == '\0') {
        return false;
    }

    size_t length = strlen(path);

    return length < KCT_STORAGE_CONTROLLERS_SDCARD_PATH_CAPACITY - 16u &&
        path[length - 1u] != '/';
}

/// @brief Accept only a single filename, never a parent or absolute path.
static bool kct_storage_controllers_sdcard_filename_is_valid(const char *name)
{
    if(name == NULL || name[0] == '\0' || name[0] == '.') {
        return false;
    }

    for(size_t index = 0u; name[index] != '\0'; index++) {
        char character = name[index];

        if(!((character >= 'a' && character <= 'z') ||
            (character >= 'A' && character <= 'Z') ||
            (character >= '0' && character <= '9') ||
            character == '_' || character == '-' || character == '.')) {
            return false;
        }
    }

    return true;
}

/// @brief Construct a bounded absolute path without storing a heap string.
static esp_err_t kct_storage_controllers_sdcard_make_path(
    const kct_storage_controllers_sdcard *storage,
    const char *filename,
    char *path,
    size_t capacity)
{
    if(storage == NULL || !storage->mounted ||
        !kct_storage_controllers_sdcard_filename_is_valid(filename) ||
        path == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    int written = snprintf(path, capacity, "%s/%s", storage->mount_point,
        filename);

    if(written < 0 || written >= KCT_STORAGE_CONTROLLERS_SDCARD_PATH_CAPACITY) {
        return ESP_ERR_INVALID_SIZE;
    }

    return ESP_OK;
}

/// @brief Reserve an active file operation before reading mount state.
/// @details This guard closes the race between fopen() and unmounting. The
/// const APIs still modify the caller-owned instance's internal counters;
/// the object itself must therefore be created as mutable storage.
static esp_err_t kct_sdcard_begin_operation(
    const kct_storage_controllers_sdcard *storage)
{
    if(storage == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    // The public const pointer describes the user's view of a volume. Only
    // the internal atomic bookkeeping is modified by the implementation.
    kct_storage_controllers_sdcard *instance =
        (kct_storage_controllers_sdcard *)storage;

    if(atomic_load(&instance->closing)) {
        return ESP_ERR_INVALID_STATE;
    }

    atomic_fetch_add(&instance->active_operations, 1u);

    if(atomic_load(&instance->closing) || !instance->mounted) {
        atomic_fetch_sub(&instance->active_operations, 1u);
        return ESP_ERR_INVALID_STATE;
    }

    return ESP_OK;
}

/// @brief End the operation only after every FILE and mount access is done.
static void kct_sdcard_end_operation(
    const kct_storage_controllers_sdcard *storage)
{
    kct_storage_controllers_sdcard *instance =
        (kct_storage_controllers_sdcard *)storage;
    atomic_fetch_sub(&instance->active_operations, 1u);
}

/// @brief Initialise an unconnected configuration with a separate SPI bus.
esp_err_t kct_storage_controllers_sdcard_get_default_configuration(
    kct_storage_controllers_sdcard_configuration *configuration)
{
    if(configuration == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    memset(configuration, 0, sizeof(*configuration));

    configuration->mount_point =
        kct_storage_controllers_sdcard_default_mount_point;
    configuration->host_id = SPI2_HOST;
    configuration->chip_select_gpio_number = GPIO_NUM_NC;
    configuration->clock_gpio_number = GPIO_NUM_NC;
    configuration->mosi_gpio_number = GPIO_NUM_NC;
    configuration->miso_gpio_number = GPIO_NUM_NC;
    configuration->maximum_open_files =
        KCT_STORAGE_CONTROLLERS_SDCARD_DEFAULT_OPEN_FILES;

    return ESP_OK;
}

/// @brief Mount FAT storage without formatting failed or unknown media.
esp_err_t kct_storage_controllers_sdcard_initialize(
    kct_storage_controllers_sdcard *storage,
    const kct_storage_controllers_sdcard_configuration *configuration)
{
    if(storage == NULL || configuration == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if(storage->mounted || storage->bus_owned) {
        return ESP_ERR_INVALID_STATE;
    }

    // Check the selected controller against the ESP-IDF target's actual
    // host enumeration, before touching pins or allocating any SPI bus.
    // SPI3 is absent from SPI_HOST_MAX on smaller ESP chips.
    if(configuration->host_id < SPI2_HOST ||
        configuration->host_id >= SPI_HOST_MAX) {
        return ESP_ERR_NOT_SUPPORTED;
    }

    if(!kct_storage_controllers_sdcard_mount_path_is_valid(
        configuration->mount_point) ||
        configuration->maximum_open_files == 0u ||
        !kct_storage_controllers_sdcard_gpio_is_valid(
            configuration->chip_select_gpio_number, true) ||
        !kct_storage_controllers_sdcard_gpio_is_valid(
            configuration->clock_gpio_number, true) ||
        !kct_storage_controllers_sdcard_gpio_is_valid(
            configuration->mosi_gpio_number, true) ||
        !kct_storage_controllers_sdcard_gpio_is_valid(
            configuration->miso_gpio_number, false)) {
        return ESP_ERR_INVALID_ARG;
    }

    if(configuration->chip_select_gpio_number ==
        configuration->clock_gpio_number ||
        configuration->chip_select_gpio_number ==
            configuration->mosi_gpio_number ||
        configuration->chip_select_gpio_number ==
            configuration->miso_gpio_number ||
        configuration->clock_gpio_number == configuration->mosi_gpio_number ||
        configuration->clock_gpio_number == configuration->miso_gpio_number ||
        configuration->mosi_gpio_number == configuration->miso_gpio_number) {
        return ESP_ERR_INVALID_ARG;
    }

    spi_bus_config_t bus_config = {
        .mosi_io_num = configuration->mosi_gpio_number,
        .miso_io_num = configuration->miso_gpio_number,
        .sclk_io_num = configuration->clock_gpio_number,
        .quadwp_io_num = GPIO_NUM_NC,
        .quadhd_io_num = GPIO_NUM_NC,
        .max_transfer_sz = 0
    };

    esp_err_t result = ESP_OK;

    // An existing host belongs to its creator. Mounting a device onto a
    // borrowed bus must not call spi_bus_initialize() a second time.
    // Only an independently created host is released by this instance.
    if(!configuration->borrow_spi_bus) {
        result = spi_bus_initialize(configuration->host_id,
            &bus_config, SPI_DMA_CH_AUTO);

        if(result != ESP_OK) {
            return result;
        }

        storage->bus_owned = true;
    }

    storage->host_id = configuration->host_id;

    sdmmc_host_t host = SDSPI_HOST_DEFAULT();
    host.slot = configuration->host_id;

    sdspi_device_config_t slot = SDSPI_DEVICE_CONFIG_DEFAULT();
    slot.host_id = configuration->host_id;
    slot.gpio_cs = configuration->chip_select_gpio_number;

    esp_vfs_fat_mount_config_t filesystem = {
        .format_if_mount_failed = false,
        .max_files = configuration->maximum_open_files,
        .allocation_unit_size = 0
    };

    sdmmc_card_t *card = NULL;

    result = esp_vfs_fat_sdspi_mount(configuration->mount_point, &host,
        &slot, &filesystem, &card);

    if(result != ESP_OK) {
        if(storage->bus_owned) {
            esp_err_t release = spi_bus_free(configuration->host_id);

            if(release == ESP_OK) {
                storage->bus_owned = false;
            }
        }

        return result;
    }

    storage->card = card;
    storage->mount_point = configuration->mount_point;
    storage->mounted = true;

    return ESP_OK;
}

/// @brief Read the SD-card connections from the generated MCU-board object.
esp_err_t kct_storage_controllers_sdcard_initialize_from_build_profile(
    kct_storage_controllers_sdcard *storage)
{
    if(storage == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    const kct_device_configuration_mcu_controller_boards_build_configuration
        *profile =
        kct_device_configuration_get_mcu_controller_boards_build_profile();

    if(profile == NULL ||
        (profile->sd_card_spi_host !=
            KCT_MCU_CONTROLLER_BOARDS_SD_CARD_SPI_HOST_SPI2 &&
         profile->sd_card_spi_host !=
            KCT_MCU_CONTROLLER_BOARDS_SD_CARD_SPI_HOST_SPI3)) {
        return ESP_ERR_NOT_SUPPORTED;
    }

    const gpio_num_t *pins = profile->fixed_gpio_numbers;

    kct_storage_controllers_sdcard_configuration configuration = {0};
    esp_err_t result =
        kct_storage_controllers_sdcard_get_default_configuration(
            &configuration);

    if(result != ESP_OK) {
        return result;
    }

    configuration.chip_select_gpio_number =
        pins[KCT_MCU_CONTROLLER_BOARDS_FIXED_GPIO_SD_CARD_CHIP_SELECT];
    configuration.mosi_gpio_number =
        pins[KCT_MCU_CONTROLLER_BOARDS_FIXED_GPIO_SD_CARD_COMMAND];
    configuration.clock_gpio_number =
        pins[KCT_MCU_CONTROLLER_BOARDS_FIXED_GPIO_SD_CARD_CLOCK];
    configuration.miso_gpio_number =
        pins[KCT_MCU_CONTROLLER_BOARDS_FIXED_GPIO_SD_CARD_DATA_ZERO];

    // Profile values map to ESP-IDF's SPI2/SPI3 indices. Do not guess a
    // controller from the number of peripherals; the mount checks the
    // target's SPI_HOST_MAX before acquiring resources.
    configuration.host_id = (spi_host_device_t)profile->sd_card_spi_host;

    // A generic or incomplete YAML is not a physical SD-card pinout.
    if(configuration.chip_select_gpio_number == GPIO_NUM_NC ||
        configuration.mosi_gpio_number == GPIO_NUM_NC ||
        configuration.clock_gpio_number == GPIO_NUM_NC ||
        configuration.miso_gpio_number == GPIO_NUM_NC) {
        return ESP_ERR_NOT_SUPPORTED;
    }

    return kct_storage_controllers_sdcard_initialize(storage, &configuration);
}

/// @brief Unmount the card before releasing a bus owned by this driver.
esp_err_t kct_storage_controllers_sdcard_deinitialize(
    kct_storage_controllers_sdcard *storage)
{
    if(storage == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    // Only one shutdown owns the volume. File operations double-check this
    // flag after reserving a slot, so they cannot touch a released FAT mount.
    if(atomic_exchange(&storage->closing, true)) {
        return ESP_ERR_INVALID_STATE;
    }

    esp_err_t result = ESP_OK;

    if(!storage->mounted && !storage->bus_owned) {
        result = ESP_ERR_INVALID_STATE;
    } else if(atomic_load(&storage->active_operations) != 0u ||
        atomic_load(&storage->open_streams) != 0u) {
        // An open stream or a text operation still uses the filesystem.
        // Preserve the mount, release the shutdown gate, and allow a retry.
        result = ESP_ERR_INVALID_STATE;
    } else {
        if(storage->mounted) {
            result = esp_vfs_fat_sdcard_unmount(storage->mount_point,
                storage->card);
            if(result == ESP_OK) {
                storage->mounted = false;
                storage->card = NULL;
                storage->mount_point = NULL;
            }
        }

        // Only release an owned SPI bus after the FAT volume is unmounted.
        if(result == ESP_OK && storage->bus_owned) {
            result = spi_bus_free(storage->host_id);
            if(result == ESP_OK) {
                storage->bus_owned = false;
            }
        }
    }

    // If a hardware cleanup failed, ownership remains recorded. Returning
    // to the usable state lets the caller retry deinitialisation safely.
    atomic_store(&storage->closing, false);
    return result;
}

/// @brief Write a text file, checking the write result and close status.
esp_err_t kct_storage_controllers_sdcard_set(
    const kct_storage_controllers_sdcard *storage,
    const char *filename,
    const char *contents)
{
    // Reject an oversized write before opening or replacing the file.
    size_t length = 0u;
    esp_err_t result = kct_storage_controllers_check_text_size(
        contents, &length);
    if(result != ESP_OK) {
        return result;
    }

    result = kct_sdcard_begin_operation(storage);
    if(result != ESP_OK) {
        return result;
    }

    char path[KCT_STORAGE_CONTROLLERS_SDCARD_PATH_CAPACITY] = {0};
    result = kct_storage_controllers_sdcard_make_path(
        storage, filename, path, sizeof(path));

    if(result == ESP_OK) {
        FILE *file = fopen(path, "w");
        if(file == NULL) {
            result = ESP_FAIL;
        } else {
            size_t written = fwrite(contents, 1u, length, file);
            int close_result = fclose(file);
            if(written != length || close_result != 0) {
                result = ESP_FAIL;
            }
        }
    }

    kct_sdcard_end_operation(storage);
    return result;
}

/// @brief Stage a replacement file and publish it only after synchronisation.
/// @details The current file is not opened or truncated. A failed publish
/// leaves it untouched; leftover staging data is removed where possible.
/// @note FAT rename semantics depend on ESP-IDF configuration. Replacing an
/// existing filename may return ESP_FAIL rather than being atomic. Power-loss
/// durability is not guaranteed by FAT or by the SD card hardware.
esp_err_t kct_storage_controllers_sdcard_set_durable(
    const kct_storage_controllers_sdcard *storage,
    const char *filename,
    const char *contents)
{
    // Reject an oversized write before opening or replacing the file.
    size_t length = 0u;
    esp_err_t result = kct_storage_controllers_check_text_size(
        contents, &length);
    if(result != ESP_OK) {
        return result;
    }

    result = kct_sdcard_begin_operation(storage);
    if(result != ESP_OK) {
        return result;
    }

    char destination[KCT_STORAGE_CONTROLLERS_SDCARD_PATH_CAPACITY] = {0};
    char staging[KCT_STORAGE_CONTROLLERS_SDCARD_PATH_CAPACITY] = {0};
    result = kct_storage_controllers_sdcard_make_path(
        storage, filename, destination, sizeof(destination));

    if(result == ESP_OK) {
        int count = snprintf(staging, sizeof(staging), "%s.tmp", destination);
        if(count < 0 || (size_t)count >= sizeof(staging)) {
            result = ESP_ERR_INVALID_SIZE;
        }
    }

    if(result == ESP_OK) {
        // The staging name belongs to this operation. Never remove the old
        // destination on a failed rename, as this risks losing valid data.
        FILE *file = fopen(staging, "w");
        if(file == NULL) {
            result = ESP_FAIL;
        } else {
            size_t written = fwrite(contents, 1u, length, file);
            bool write_ok = written == length && fflush(file) == 0;

            if(write_ok) {
                write_ok = fsync(fileno(file)) == 0;
            }

            if(fclose(file) != 0) {
                write_ok = false;
            }

            if(!write_ok) {
                remove(staging);
                result = ESP_FAIL;
            } else if(rename(staging, destination) != 0) {
                remove(staging);
                result = ESP_FAIL;
            }
        }
    }

    kct_sdcard_end_operation(storage);
    return result;
}

/// @brief Read an entire text file and explicitly reject truncation.
esp_err_t kct_storage_controllers_sdcard_get(
    const kct_storage_controllers_sdcard *storage,
    const char *filename,
    char *contents,
    size_t capacity)
{
    esp_err_t size_result = kct_storage_controllers_check_text_capacity(
        contents, capacity);
    if(size_result != ESP_OK) {
        return size_result;
    }
    contents[0] = '\0';

    esp_err_t result = kct_sdcard_begin_operation(storage);
    if(result != ESP_OK) {
        return result;
    }

    char path[KCT_STORAGE_CONTROLLERS_SDCARD_PATH_CAPACITY] = {0};
    result = kct_storage_controllers_sdcard_make_path(
        storage, filename, path, sizeof(path));

    if(result == ESP_OK) {
        FILE *file = fopen(path, "r");
        if(file == NULL) {
            result = errno == ENOENT ? ESP_ERR_NOT_FOUND : ESP_FAIL;
        } else {
            size_t count = fread(contents, 1u, capacity - 1u, file);
            bool read_failed = ferror(file) != 0;
            bool truncated = false;

            if(!read_failed && count == capacity - 1u) {
                int next_character = fgetc(file);
                read_failed = ferror(file) != 0;
                truncated = !read_failed && next_character != EOF;
            }

            int close_result = fclose(file);
            if(read_failed || close_result != 0) {
                result = ESP_FAIL;
            } else if(truncated) {
                result = ESP_ERR_INVALID_SIZE;
            } else {
                contents[count] = '\0';
            }

            if(result != ESP_OK) {
                contents[0] = '\0';
            }
        }
    }

    kct_sdcard_end_operation(storage);
    return result;
}

/// @brief Return the borrowed mount-point string while mounted.
const char *kct_storage_controllers_sdcard_get_mount_point(
    const kct_storage_controllers_sdcard *storage)
{
    if(kct_sdcard_begin_operation(storage) != ESP_OK) {
        return NULL;
    }

    const char *path = storage->mount_point;
    kct_sdcard_end_operation(storage);
    return path;
}

/// @brief Return the logical mount state without accessing the SPI bus.
kct_storage_controllers_sdcard_status
kct_storage_controllers_sdcard_get_status(
    const kct_storage_controllers_sdcard *storage)
{
    if(kct_sdcard_begin_operation(storage) != ESP_OK) {
        return KCT_STORAGE_CONTROLLERS_SDCARD_UNMOUNTED;
    }

    kct_sdcard_end_operation(storage);
    return KCT_STORAGE_CONTROLLERS_SDCARD_MOUNTED;
}

/// @brief Open a caller-owned streaming handle with no retained file cache.
esp_err_t kct_storage_controllers_sdcard_stream_open(
    kct_storage_controllers_sdcard *storage,
    kct_storage_controllers_sdcard_stream *stream,
    const char *filename,
    kct_storage_controllers_sdcard_stream_mode mode)
{
    if(stream == NULL || stream->file != NULL ||
        mode < KCT_STORAGE_CONTROLLERS_SDCARD_STREAM_READ ||
        mode > KCT_STORAGE_CONTROLLERS_SDCARD_STREAM_APPEND) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t result = kct_sdcard_begin_operation(storage);
    if(result != ESP_OK) {
        return result;
    }

    char path[KCT_STORAGE_CONTROLLERS_SDCARD_PATH_CAPACITY] = {0};
    result = kct_storage_controllers_sdcard_make_path(
        storage, filename, path, sizeof(path));

    if(result == ESP_OK) {
        const char *open_mode = "rb";

        if(mode == KCT_STORAGE_CONTROLLERS_SDCARD_STREAM_WRITE) {
            open_mode = "wb";
        } else if(mode == KCT_STORAGE_CONTROLLERS_SDCARD_STREAM_APPEND) {
            open_mode = "ab";
        }

        FILE *file = fopen(path, open_mode);
        if(file == NULL) {
            result = errno == ENOENT ? ESP_ERR_NOT_FOUND : ESP_FAIL;
        } else {
            // Count the stream BEFORE dropping the operation reservation.
            // That prevents shutdown between fopen and publishing ownership.
            atomic_fetch_add(&storage->open_streams, 1u);
            stream->file = file;
            stream->storage = storage;
            stream->writable =
                mode != KCT_STORAGE_CONTROLLERS_SDCARD_STREAM_READ;
        }
    }

    kct_sdcard_end_operation(storage);
    return result;
}

/// @brief Read data from a stream, distinguishing EOF from stream errors.
esp_err_t kct_storage_controllers_sdcard_stream_read(
    kct_storage_controllers_sdcard_stream *stream,
    uint8_t *data,
    size_t capacity,
    size_t *bytes_read)
{
    if(bytes_read != NULL) {
        *bytes_read = 0u;
    }
    if(stream == NULL || stream->file == NULL || bytes_read == NULL ||
        stream->writable || data == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    // Refuse oversized requests before reading or moving the file position.
    esp_err_t result = kct_storage_controllers_check_stream_size(
        data, capacity);
    if(result != ESP_OK) {
        return result;
    }

    if(capacity == 0u) {
        return ESP_OK;
    }

    size_t count = fread(data, 1u, capacity, stream->file);

    if(ferror(stream->file) != 0) {
        return ESP_FAIL;
    }

    *bytes_read = count;
    return ESP_OK;
}

/// @brief Write binary bytes without temporary allocations.
esp_err_t kct_storage_controllers_sdcard_stream_write(
    kct_storage_controllers_sdcard_stream *stream,
    const uint8_t *data,
    size_t length)
{
    if(stream == NULL || stream->file == NULL || !stream->writable) {
        return ESP_ERR_INVALID_ARG;
    }

    // Refuse oversized writes without changing the file position.
    esp_err_t result = kct_storage_controllers_check_stream_size(
        data, length);
    if(result != ESP_OK) {
        return result;
    }

    if(length == 0u) {
        return ESP_OK;
    }

    return fwrite(data, 1u, length, stream->file) == length ?
        ESP_OK : ESP_FAIL;
}

/// @brief Report flush and close failures without leaking the FILE handle.
esp_err_t kct_storage_controllers_sdcard_stream_close(
    kct_storage_controllers_sdcard_stream *stream)
{
    if(stream == NULL || stream->file == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    int flush_result = 0;

    if(stream->writable) {
        flush_result = fflush(stream->file);
    }

    int close_result = fclose(stream->file);

    // fclose() invalidates the FILE handle even when it reports a failure.
    // Decrement once and clear the borrowed references on every close path.
    if(stream->storage != NULL) {
        // A stream is registered exactly once by a successful open. Keep
        // this final decrement after fclose(), not before it.
        atomic_fetch_sub(&stream->storage->open_streams, 1u);
    }

    stream->file = NULL;
    stream->storage = NULL;
    stream->writable = false;

    return flush_result == 0 && close_result == 0 ? ESP_OK : ESP_FAIL;
}

// End of file.
