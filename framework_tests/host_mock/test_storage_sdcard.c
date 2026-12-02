///
/// @file test_storage_sdcard.c
///
/// @brief Verify profile-driven microSD, SPI ownership and file operations.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

// Track SPI bus ownership and mount calls while using a temporary host folder
// for file operations. No actual SD card or block device is needed.
// The SD SPI transport and mounting calls are mocked, while file I/O uses a
// real temporary host directory. Counters expose bus ownership and cleanup
// failures; all test files stay outside the framework source tree.

#include <assert.h>
#include <stdbool.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "driver/sdspi_host.h"
#include "esp_vfs_fat.h"
#include "kct_storage_controllers.h"
#include "kct_storage_controllers_transfer_limits.h"
#include "kct_device_configuration_mcu_controller_boards.h"

static int bus_initialisations;
static int bus_releases;
static int successful_bus_releases;
static int mounts;
static int unmounts;
// Separate failure switches cover mounting, unmounting and bus release.
static bool fail_mount;
static bool fail_unmount;
static bool fail_bus_free;
static spi_host_device_t last_host;
static gpio_num_t last_mosi;
static gpio_num_t last_miso;
static gpio_num_t last_clock;
static gpio_num_t last_chip_select;
static sdmmc_card_t mock_card = {0};
static kct_mcu_controller_boards_sd_card_spi_host selected_sd_host =
    KCT_MCU_CONTROLLER_BOARDS_SD_CARD_SPI_HOST_SPI3;

/// @brief Initialise a fake SPI bus and record its physical signal selection.
/// @details Capture GPIO and host selections so SD pin mapping is checked
/// before file I/O.
esp_err_t spi_bus_initialize(spi_host_device_t host,
    const spi_bus_config_t *configuration,
    int dma)
{
    assert(dma == SPI_DMA_CH_AUTO);
    assert(configuration != NULL);

    bus_initialisations++;
    last_host = host;
    last_mosi = configuration->mosi_io_num;
    last_miso = configuration->miso_io_num;
    last_clock = configuration->sclk_io_num;

    return ESP_OK;
}

/// @brief Model successful bus release or an injected cleanup error.
/// @details Count every attempt separately from successful releases for retry
/// assertions.
esp_err_t spi_bus_free(spi_host_device_t host)
{
    assert(host == last_host);
    bus_releases++;

    if(!fail_bus_free) {
        successful_bus_releases++;
    }

    return fail_bus_free ? ESP_FAIL : ESP_OK;
}

/// @brief Only verify the mount arguments; use the real host filesystem.
/// @details Use a host directory as the FAT mount point, with an injected mount
/// failure.
esp_err_t esp_vfs_fat_sdspi_mount(const char *path,
    const sdmmc_host_t *host,
    const sdspi_device_config_t *slot,
    const esp_vfs_fat_mount_config_t *mount,
    sdmmc_card_t **card)
{
    assert(path != NULL);
    assert(host != NULL && slot != NULL && mount != NULL);
    assert(!mount->format_if_mount_failed);
    assert(host->slot == slot->host_id);
    assert(mount->max_files == 3);

    last_chip_select = slot->gpio_cs;
    mounts++;

    if(fail_mount) {
        return ESP_FAIL;
    }

    *card = &mock_card;
    return ESP_OK;
}

/// @brief Record whether the filesystem is unmounted before bus release.
/// @details Count unmount attempts and optionally delay bus release by
/// returning an error.
esp_err_t esp_vfs_fat_sdcard_unmount(const char *path, sdmmc_card_t *card)
{
    assert(path != NULL);
    assert(card == &mock_card);
    // Failed release attempts must not count as completed bus releases.
    assert(successful_bus_releases < bus_initialisations);
    unmounts++;

    return fail_unmount ? ESP_FAIL : ESP_OK;
}

/// @brief Provide the same four SD pins as the generated Guition YAML profile.
/// @details Expose the selected board SPI pins to the real SD
/// default-configuration reader.
const kct_device_configuration_mcu_controller_boards_build_configuration *
kct_device_configuration_get_mcu_controller_boards_build_profile(void)
{
    static
        kct_device_configuration_mcu_controller_boards_build_configuration
        guition = {
            .sd_card_spi_host =
                KCT_MCU_CONTROLLER_BOARDS_SD_CARD_SPI_HOST_SPI3,
            .fixed_gpio_numbers = {
                [KCT_MCU_CONTROLLER_BOARDS_FIXED_GPIO_SD_CARD_CHIP_SELECT]
                    = 10,
                [KCT_MCU_CONTROLLER_BOARDS_FIXED_GPIO_SD_CARD_COMMAND] = 11,
                [KCT_MCU_CONTROLLER_BOARDS_FIXED_GPIO_SD_CARD_CLOCK] = 12,
                [KCT_MCU_CONTROLLER_BOARDS_FIXED_GPIO_SD_CARD_DATA_ZERO] = 13
            }
        };

    // Host tests can select the board's declared controller independently
    // of the simulated chip's number of SPI peripherals.
    guition.sd_card_spi_host = selected_sd_host;
    return &guition;
}

/// @brief Test profile GPIO mapping, lifecycle and real text file handling.
/// @details Exercise text transfer limits, path traversal rejection and
/// teardown retries on the mock card.
int main(void)
{
    // First verify default SPI setup and idempotent cleanup.
    // Then exercise file operations and injected mount failures.
    kct_storage_controllers storage = {0};

    assert(kct_storage_controllers_initialize(&storage) == ESP_OK);
    assert(last_host == SPI3_HOST);
    assert(last_chip_select == 10);
    assert(last_mosi == 11);
    assert(last_miso == 13);
    assert(last_clock == 12);
    assert(strcmp(kct_storage_controllers_get_mount_point(&storage),
        "/sdcard") == 0);
    assert(kct_storage_controllers_initialize(&storage) ==
        ESP_ERR_INVALID_STATE);
    assert(kct_storage_controllers_deinitialize(&storage) == ESP_OK);
    assert(kct_storage_controllers_get_mount_point(&storage) == NULL);
    assert(bus_initialisations == successful_bus_releases);

    // The same four board pins may be wired to a selected SPI2 host instead.
    // Changing the profile must change the chosen host without any macro.
    selected_sd_host = KCT_MCU_CONTROLLER_BOARDS_SD_CARD_SPI_HOST_SPI2;
    assert(kct_storage_controllers_initialize(&storage) == ESP_OK);
    assert(last_host == SPI2_HOST);
    assert(kct_storage_controllers_deinitialize(&storage) == ESP_OK);

    // An explicit 'none' profile must never fall back to SPI2 or SPI3.
    selected_sd_host = KCT_MCU_CONTROLLER_BOARDS_SD_CARD_SPI_HOST_NONE;
    int buses_before_no_host = bus_initialisations;
    assert(kct_storage_controllers_initialize(&storage) ==
        ESP_ERR_NOT_SUPPORTED);
    assert(bus_initialisations == buses_before_no_host);
    selected_sd_host = KCT_MCU_CONTROLLER_BOARDS_SD_CARD_SPI_HOST_SPI3;

    // Host file I/O tests verify paths and errors, not SD electrical timing.
    // Use an actual temporary host directory to exercise both file APIs.
    char directory[] = "/tmp/kct-storage-XXXXXX";
    assert(mkdtemp(directory) != NULL);

    kct_storage_controllers_sdcard_configuration configuration = {0};
    assert(kct_storage_controllers_sdcard_get_default_configuration(
        &configuration) ==
        ESP_OK);
    // Explicit callers get a safe SPI2 default, never an inferred SPI3.
    // A configured board profile selects SPI3 separately above.
    assert(configuration.host_id == SPI2_HOST);
    configuration.mount_point = directory;
    configuration.chip_select_gpio_number = 10;
    configuration.mosi_gpio_number = 11;
    configuration.clock_gpio_number = 12;
    configuration.miso_gpio_number = 13;

    // An unavailable host must fail before any SPI bus initialisation.
    int bus_count_before_invalid_host = bus_initialisations;
    configuration.host_id = SPI_HOST_MAX;
    assert(kct_storage_controllers_initialize_with_configuration(&storage,
        &configuration) == ESP_ERR_NOT_SUPPORTED);
    assert(bus_initialisations == bus_count_before_invalid_host);
    configuration.host_id = SPI2_HOST;

    assert(kct_storage_controllers_initialize_with_configuration(&storage,
        &configuration) == ESP_OK);
    assert(kct_storage_controllers_set(&storage, "hello.txt",
        "Hello, SD card!\n") ==
        ESP_OK);

    // The staged API creates or replaces a file without first truncating it.
    assert(kct_storage_controllers_set_durable(&storage,
        "settings.txt", "first") == ESP_OK);
    assert(kct_storage_controllers_set_durable(&storage,
        "settings.txt", "second") == ESP_OK);

    char staged_path[180] = {0};
    snprintf(staged_path, sizeof(staged_path), "%s/settings.txt.tmp",
        directory);
    assert(access(staged_path, F_OK) != 0);

    char contents[64] = {0};
    assert(kct_storage_controllers_get(&storage, "hello.txt", contents,
        sizeof(contents)) == ESP_OK);
    assert(strcmp(contents, "Hello, SD card!\n") == 0);
    assert(kct_storage_controllers_get(&storage, "settings.txt", contents,
        sizeof(contents)) == ESP_OK);
    assert(strcmp(contents, "second") == 0);

    // A rejected oversized text write must never truncate an existing file.
    const size_t text_limit = KCT_STORAGE_CONTROLLERS_MAX_TEXT_BYTES;
    char *large_text = malloc(text_limit + 2u);
    char *large_output = malloc(text_limit + 1u);
    assert(large_text != NULL && large_output != NULL);
    memset(large_text, 'T', text_limit + 1u);
    large_text[text_limit + 1u] = '\0';
    assert(kct_storage_controllers_set(&storage, "settings.txt",
        large_text) == ESP_ERR_INVALID_SIZE);
    assert(kct_storage_controllers_set_durable(&storage, "settings.txt",
        large_text) == ESP_ERR_INVALID_SIZE);
    assert(kct_storage_controllers_get(&storage, "settings.txt", contents,
        sizeof(contents)) == ESP_OK);
    assert(strcmp(contents, "second") == 0);

    // The exact text limit succeeds. Its read needs room for the end marker.
    large_text[text_limit] = '\0';
    assert(kct_storage_controllers_set(&storage, "limit.txt",
        large_text) == ESP_OK);
    assert(kct_storage_controllers_get(&storage, "limit.txt",
        large_output, text_limit + 1u) == ESP_OK);
    assert(memcmp(large_text, large_output, text_limit + 1u) == 0);
    assert(kct_storage_controllers_get(&storage, "limit.txt",
        large_output, text_limit) == ESP_ERR_INVALID_SIZE);
    assert(large_output[0] == '\0');
    assert(kct_storage_controllers_get(&storage, "limit.txt",
        large_output, text_limit + 2u) == ESP_ERR_INVALID_SIZE);

    // Files made outside this API must also be rejected if too large.
    char oversized_path[180] = {0};
    snprintf(oversized_path, sizeof(oversized_path), "%s/oversize.txt",
        directory);
    FILE *oversized_file = fopen(oversized_path, "wb");
    assert(oversized_file != NULL);
    assert(fwrite(large_text, 1u, text_limit, oversized_file) == text_limit);
    assert(fputc('X', oversized_file) == 'X');
    assert(fclose(oversized_file) == 0);
    assert(kct_storage_controllers_get(&storage, "oversize.txt",
        large_output, text_limit + 1u) == ESP_ERR_INVALID_SIZE);
    assert(large_output[0] == '\0');
    free(large_text);
    free(large_output);

    // Empty, exact-fit and undersized destination buffers are distinct.
    assert(kct_storage_controllers_set(&storage, "empty.txt", "") == ESP_OK);
    char empty_result[1] = {'x'};
    assert(kct_storage_controllers_get(&storage, "empty.txt", empty_result,
        sizeof(empty_result)) == ESP_OK);
    assert(empty_result[0] == '\0');

    char exact_result[sizeof("Hello, SD card!\n")] = {0};
    assert(kct_storage_controllers_get(&storage, "hello.txt", exact_result,
        sizeof(exact_result)) == ESP_OK);
    assert(strcmp(exact_result, "Hello, SD card!\n") == 0);

    assert(kct_storage_controllers_get(&storage, "missing.txt", contents,
        sizeof(contents)) == ESP_ERR_NOT_FOUND);
    assert(kct_storage_controllers_get(&storage, "../bad", contents,
        sizeof(contents)) == ESP_ERR_INVALID_ARG);
    assert(kct_storage_controllers_set(&storage, "../bad", "No") ==
        ESP_ERR_INVALID_ARG);

    // Binary streams work without intermediate heap buffers or text parsing.
    assert(kct_storage_controllers_get_status(&storage) ==
        KCT_STORAGE_CONTROLLERS_SDCARD_MOUNTED);
    kct_storage_controllers_stream stream = {0};
    const uint8_t binary[] = {0u, 0xFFu, 23u};
    assert(kct_storage_controllers_stream_open(&storage, &stream,
        "test.bin", KCT_STORAGE_CONTROLLERS_SDCARD_STREAM_WRITE) == ESP_OK);
    assert(kct_storage_controllers_stream_write(&stream, binary,
        sizeof(binary)) == ESP_OK);
    assert(kct_storage_controllers_stream_write(&stream, binary,
        KCT_STORAGE_CONTROLLERS_MAX_STREAM_BYTES + 1u) ==
        ESP_ERR_INVALID_SIZE);
    assert(kct_storage_controllers_stream_write(&stream, NULL,
        1u) == ESP_ERR_INVALID_ARG);
    assert(kct_storage_controllers_stream_write(&stream, NULL,
        0u) == ESP_OK);
    assert(storage.sdcard.open_streams == 1u);
    assert(kct_storage_controllers_deinitialize(&storage) ==
        ESP_ERR_INVALID_STATE);
    assert(kct_storage_controllers_stream_close(&stream) == ESP_OK);
    assert(storage.sdcard.open_streams == 0u);
    assert(kct_storage_controllers_stream_open(&storage, &stream,
        "test.bin", KCT_STORAGE_CONTROLLERS_SDCARD_STREAM_READ) == ESP_OK);
    uint8_t read_binary[4] = {0};
    size_t read_count = 0u;
    read_count = 99u;
    assert(kct_storage_controllers_stream_read(&stream, read_binary,
        KCT_STORAGE_CONTROLLERS_MAX_STREAM_BYTES + 1u,
        &read_count) == ESP_ERR_INVALID_SIZE);
    assert(read_count == 0u);
    assert(kct_storage_controllers_stream_read(&stream,
        read_binary, sizeof(read_binary), &read_count) == ESP_OK);
    assert(read_count == sizeof(binary));
    assert(memcmp(binary, read_binary, sizeof(binary)) == 0);
    assert(kct_storage_controllers_stream_read(&stream,
        read_binary, sizeof(read_binary), &read_count) == ESP_OK);
    assert(read_count == 0u);
    assert(kct_storage_controllers_stream_close(&stream) == ESP_OK);

    // An exact 64 KiB stream transfer succeeds without a temporary buffer.
    size_t chunk_size = KCT_STORAGE_CONTROLLERS_MAX_STREAM_BYTES;
    uint8_t *chunk = malloc(chunk_size);
    assert(chunk != NULL);
    memset(chunk, 0xA5, chunk_size);
    assert(kct_storage_controllers_stream_open(&storage, &stream,
        "chunk.bin", KCT_STORAGE_CONTROLLERS_SDCARD_STREAM_WRITE) == ESP_OK);
    assert(kct_storage_controllers_stream_write(&stream, chunk,
        chunk_size) == ESP_OK);
    assert(kct_storage_controllers_stream_close(&stream) == ESP_OK);
    assert(kct_storage_controllers_stream_open(&storage, &stream,
        "chunk.bin", KCT_STORAGE_CONTROLLERS_SDCARD_STREAM_READ) == ESP_OK);
    memset(chunk, 0, chunk_size);
    assert(kct_storage_controllers_stream_read(&stream, chunk,
        chunk_size, &read_count) == ESP_OK);
    assert(read_count == chunk_size);
    assert(chunk[0] == 0xA5 && chunk[chunk_size - 1u] == 0xA5);
    assert(kct_storage_controllers_stream_close(&stream) == ESP_OK);
    free(chunk);

    // F06: a text read/write is also an active use of the FAT mount.
    // Simulate an admitted operation to check the unmount gate directly.
    atomic_fetch_add(&storage.sdcard.active_operations, 1u);
    assert(kct_storage_controllers_deinitialize(&storage) ==
        ESP_ERR_INVALID_STATE);
    assert(storage.sdcard.mounted);
    atomic_fetch_sub(&storage.sdcard.active_operations, 1u);
    assert(kct_storage_controllers_set(&storage, "after.txt", "safe") ==
        ESP_OK);

    char short_buffer[3] = {0};
    assert(kct_storage_controllers_get(&storage, "hello.txt", short_buffer,
        sizeof(short_buffer)) == ESP_ERR_INVALID_SIZE);
    assert(kct_storage_controllers_deinitialize(&storage) == ESP_OK);
    assert(kct_storage_controllers_get_status(&storage) ==
        KCT_STORAGE_CONTROLLERS_SDCARD_UNMOUNTED);

    // Directory entries exercise the error path on platforms that allow
    // opening directories as streams. All failures leave the result empty.
    char subdirectory[180] = {0};
    snprintf(subdirectory, sizeof(subdirectory), "%s/dir", directory);
    assert(mkdir(subdirectory, 0700) == 0);
    contents[0] = 'x';
    assert(kct_storage_controllers_initialize_with_configuration(&storage,
        &configuration) == ESP_OK);
    assert(kct_storage_controllers_get(&storage, "dir", contents,
        sizeof(contents)) == ESP_FAIL);
    assert(contents[0] == '\0');
    assert(kct_storage_controllers_deinitialize(&storage) == ESP_OK);
    assert(rmdir(subdirectory) == 0);

    char after_path[180] = {0};
    snprintf(after_path, sizeof(after_path), "%s/after.txt", directory);
    assert(unlink(after_path) == 0);
    char empty_path[180] = {0};
    snprintf(empty_path, sizeof(empty_path), "%s/empty.txt", directory);
    assert(unlink(empty_path) == 0);
    char binary_path[180] = {0};
    snprintf(binary_path, sizeof(binary_path), "%s/test.bin", directory);
    assert(unlink(binary_path) == 0);

    char extra_path[180] = {0};
    snprintf(extra_path, sizeof(extra_path), "%s/limit.txt", directory);
    assert(unlink(extra_path) == 0);
    snprintf(extra_path, sizeof(extra_path), "%s/chunk.bin", directory);
    assert(unlink(extra_path) == 0);
    assert(unlink(oversized_path) == 0);

    char filename[180] = {0};
    snprintf(filename, sizeof(filename), "%s/hello.txt", directory);
    assert(unlink(filename) == 0);
    char settings_path[180] = {0};
    snprintf(settings_path, sizeof(settings_path), "%s/settings.txt",
        directory);
    assert(unlink(settings_path) == 0);
    assert(rmdir(directory) == 0);

    // Invalid pins and missing cards must not steal or leak the SPI bus.
    configuration.mosi_gpio_number = GPIO_NUM_NC;
    assert(kct_storage_controllers_initialize_with_configuration(&storage,
        &configuration) == ESP_ERR_INVALID_ARG);
    configuration.mosi_gpio_number = 11;
    fail_mount = true;
    assert(kct_storage_controllers_initialize_with_configuration(&storage,
        &configuration) == ESP_FAIL);
    assert(!storage.sdcard.bus_owned);
    assert(!storage.sdcard.mounted);
    assert(bus_initialisations == successful_bus_releases);
    fail_mount = false;

    assert(kct_storage_controllers_initialize_with_configuration(&storage,
        &configuration) == ESP_OK);
    // An unmount failure retains the mount so cleanup can be retried.
    fail_unmount = true;
    assert(kct_storage_controllers_deinitialize(&storage) == ESP_FAIL);
    assert(storage.sdcard.mounted);
    fail_unmount = false;
    assert(kct_storage_controllers_deinitialize(&storage) == ESP_OK);

    // A bus-release error must preserve ownership until the next attempt.
    fail_bus_free = true;
    assert(kct_storage_controllers_initialize_with_configuration(&storage,
        &configuration) == ESP_OK);
    assert(kct_storage_controllers_deinitialize(&storage) == ESP_FAIL);
    assert(storage.sdcard.bus_owned);
    fail_bus_free = false;
    assert(kct_storage_controllers_deinitialize(&storage) == ESP_OK);
    assert(mounts == 7);
    assert(unmounts == 7);
    assert(bus_initialisations == successful_bus_releases);

    // A borrowed SPI bus is never initialised or released by storage.
    spi_bus_config_t external_bus = {0};
    assert(spi_bus_initialize(configuration.host_id, &external_bus,
        SPI_DMA_CH_AUTO) == ESP_OK);
    int original_initialisations = bus_initialisations;
    int original_releases = bus_releases;
    // Storage must not free an SPI bus that belongs to another caller.
    configuration.borrow_spi_bus = true;
    assert(kct_storage_controllers_initialize_with_configuration(&storage,
        &configuration) == ESP_OK);
    assert(!storage.sdcard.bus_owned);
    assert(kct_storage_controllers_deinitialize(&storage) == ESP_OK);
    assert(bus_initialisations == original_initialisations);
    assert(bus_releases == original_releases);
    assert(spi_bus_free(configuration.host_id) == ESP_OK);
    assert(bus_initialisations == successful_bus_releases);

    puts("PASS: storage SD card lifecycle, GPIO mapping and file I/O");
    return 0;
}

// End of file.
