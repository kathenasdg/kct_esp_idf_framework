///
/// @file kct_display_controllers_qspi.c
///
/// @brief Synchronous SPI2 hardware-QSPI transport for NV3041A and CO5300
/// displays.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

/// @note Command headers and register parameters use D0 (single-line SPI).
/// RGB565 pixel data uses D0-D3 (four-line QSPI).
/// Register commands use 0x02 00 XX 00. NV3041A pixels use 0x32 00 3C 00;
/// CO5300 starts each new pixel window with 0x32 00 2C 00.
/// One address-window write is a continuous stream: CS remains asserted
/// between DMA chunks, without repeated 0x3C headers.

#include "kct_resource_configuration.h"

#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "driver/spi_master.h"
#include "esp_heap_caps.h"
#include "esp_memory_utils.h"

#include "kct_display_controllers_qspi.h"
#include "kct_esp_microcontrollers.h"

_Static_assert(KCT_QSPI_BUFFER_COUNT == 1u || KCT_QSPI_BUFFER_COUNT == 2u,
    "QSPI needs one or two persistent buffers");

_Static_assert(KCT_QSPI_CONFIGURED_CHUNK_BYTES >= 64u &&
    KCT_QSPI_CONFIGURED_CHUNK_BYTES % 4u == 0u, "Invalid QSPI chunk size");

enum {
    // Larger DMA blocks reduce setup time for repeated LVGL pixel writes.
    // If an 8 KiB block is unavailable, the existing fallback tries less.
    KCT_QSPI_CHUNK_BYTES = KCT_QSPI_CONFIGURED_CHUNK_BYTES,
    // Register writes and caller-owned scratch memory keep their old limits.
    KCT_QSPI_REGISTER_MAXIMUM_BYTES = 512,
    KCT_QSPI_BORROWED_SCRATCH_BYTES = 512,
    // A transfer above this size must not degrade to tiny DMA blocks.
    KCT_QSPI_LARGE_TRANSFER_THRESHOLD_BYTES = 512,
    KCT_QSPI_COMMAND_PREFIX = 0x02,
    KCT_QSPI_PIXEL_PREFIX = 0x32,
    // Leave internal RAM for other tasks, even during repeated drawing.
    KCT_QSPI_INTERNAL_RESERVE_BYTES = 2048,
    // QSPI colour data is RGB565 and requires DMA-friendly chunk lengths.
    KCT_QSPI_MINIMUM_CHUNK_BYTES = 4,
    // A large frame with four-byte chunks would need far too many SPI calls.
    KCT_QSPI_LARGE_TRANSFER_MINIMUM_BYTES = 64
};

// No GPIO manually bit-banged here: the SPI master handles clock, chip select
// and all four data lanes.
/// @brief Claim the QSPI bus and device before allocating DMA memory.
/// @note The display records bus ownership so failure cleanup can retry.
static esp_err_t kct_display_controllers_qspi_open_bus(
    kct_display_controllers *display)
{
    spi_bus_config_t bus_configuration = {
        .mosi_io_num = display->configuration.data_gpio_number,
        .miso_io_num = display->configuration.qspi_data1_gpio_number,
        .sclk_io_num = display->configuration.clock_gpio_number,
        .quadwp_io_num = display->configuration.qspi_data2_gpio_number,
        .quadhd_io_num = display->configuration.qspi_data3_gpio_number,
        .max_transfer_sz = KCT_QSPI_CHUNK_BYTES
    };

    spi_device_interface_config_t device_configuration = {
        .clock_speed_hz = display->configuration.qspi_clock_frequency_hertz,
        .mode = 0,
        .spics_io_num = display->configuration.chip_select_gpio_number,
        .queue_size = 2,
        .command_bits = 0,
        .flags = SPI_DEVICE_HALFDUPLEX
    };

    if(display->configuration.qspi_host > 2u) {
        return ESP_ERR_INVALID_ARG;
    }

    spi_host_device_t spi_host = display->configuration.qspi_host == 2u ?
        SPI3_HOST : SPI2_HOST;

    esp_err_t operation_result = spi_bus_initialize(spi_host,
        &bus_configuration, SPI_DMA_CH_AUTO);
    if(operation_result != ESP_OK) {
        return operation_result;
    }
    display->qspi_bus_owned = true;

    spi_device_handle_t device_handle = NULL;
    operation_result = spi_bus_add_device(spi_host, &device_configuration,
        &device_handle);
    if(operation_result != ESP_OK) {
        return operation_result;
    }
    display->qspi_device = device_handle;

    // Two reusable DMA buffers are the default for every QSPI display.
    // Low-memory boards still work: an unsuccessful reservation leaves the
    // existing bounded, synchronous transfer path fully usable.
    (void)kct_display_controllers_qspi_prepare_fast_buffers(display);

    return ESP_OK;
}

/// @brief Release DMA buffers only when no QSPI transfer is in flight.
void kct_display_controllers_qspi_release_fast_buffers(
    kct_display_controllers *display)
{
    if(display == NULL) return;
    for(size_t index = 0u; index < 2u; index++) {
        if(display->qspi_dma_buffers[index] != NULL) {
            heap_caps_free(display->qspi_dma_buffers[index]);
            display->qspi_dma_buffers[index] = NULL;
        }
    }
    display->qspi_dma_capacity_bytes = 0u;
    display->qspi_fast_transfers_enabled = false;
}

/// @brief Reserve two same-sized DMA buffers before activating fast mode.
/// @details A failed allocation leaves the display on its original path.
esp_err_t kct_display_controllers_qspi_prepare_fast_buffers(
    kct_display_controllers *display)
{
    if(display == NULL || display->qspi_device == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    if(display->qspi_fast_transfers_enabled) return ESP_OK;

    const uint32_t capabilities = MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL;
    const size_t free_bytes = heap_caps_get_free_size(capabilities);
    size_t capacity = heap_caps_get_largest_free_block(capabilities);
    if(capacity > KCT_QSPI_CHUNK_BYTES) capacity = KCT_QSPI_CHUNK_BYTES;
    while(capacity >= 256u) {
        capacity -= capacity % KCT_QSPI_MINIMUM_CHUNK_BYTES;
        if(free_bytes < capacity * KCT_QSPI_BUFFER_COUNT +
            KCT_QSPI_INTERNAL_RESERVE_BYTES) {
            capacity /= 2u;
            continue;
        }
        display->qspi_dma_buffers[0] = heap_caps_malloc(capacity,
            capabilities);
        if(display->qspi_dma_buffers[0] != NULL) {
            if(KCT_QSPI_BUFFER_COUNT == 2u) {
                display->qspi_dma_buffers[1] = heap_caps_malloc(capacity,
                    capabilities);
            }
            if(KCT_QSPI_BUFFER_COUNT == 1u ||
                display->qspi_dma_buffers[1] != NULL) {
                display->qspi_dma_capacity_bytes = capacity;
                display->qspi_fast_transfers_enabled = true;
                return ESP_OK;
            }
        }
        // Neither a successful first buffer nor a failed second allocation
        // may leave reserved memory behind. Retry with smaller buffers.
        kct_display_controllers_qspi_release_fast_buffers(display);
        capacity /= 2u;
    }

    return ESP_ERR_NO_MEM;
}

/// @brief Release buffers, device and bus in their safe ownership order.
static esp_err_t kct_display_controllers_qspi_close_bus(
        kct_display_controllers *display)
{
    // Transfers are synchronous to the caller even in queued mode. There
    // cannot be an outstanding DMA transaction after a draw call returns.
    kct_display_controllers_qspi_release_fast_buffers(display);
    esp_err_t first_error = ESP_OK;
    if(display->qspi_device != NULL) {
        first_error = spi_bus_remove_device(display->qspi_device);
        if(first_error == ESP_OK) display->qspi_device = NULL;
    }

    if(first_error == ESP_OK && display->qspi_bus_owned) {
        spi_host_device_t spi_host =
            display->configuration.qspi_host == 2u ?
            SPI3_HOST : SPI2_HOST;
        first_error = spi_bus_free(spi_host);
        if(first_error == ESP_OK) display->qspi_bus_owned = false;
    }

    return first_error;
}

/// @brief Send a register command using reusable or temporary DMA storage.
/// @note Long parameters must fit one transaction. Prepare the buffer before
/// asserting CS so memory exhaustion cannot leave a partial register command.
static esp_err_t kct_display_controllers_qspi_transfer(
        kct_display_controllers *display,
    uint8_t prefix, uint8_t command, const uint8_t *bytes, size_t length)
{
    if(display == NULL || display->qspi_device == NULL ||
        (length > 0u && bytes == NULL) ||
        length > KCT_QSPI_REGISTER_MAXIMUM_BYTES) {
        return ESP_ERR_INVALID_ARG;
    }

    spi_transaction_t data_transaction = {0};
    uint8_t *dma_bytes = NULL;
    if(length > sizeof(data_transaction.tx_data)) {
        // The display mutex excludes pixel transfers and buffer changes.
        // Borrowed scratch takes precedence over the owned pixel buffers.
        uint8_t *buffer = display->qspi_scratch_buffer;
        if(buffer == NULL && display->qspi_fast_transfers_enabled &&
            length <= display->qspi_dma_capacity_bytes) {
            buffer = display->qspi_dma_buffers[0];
        }
        if(buffer == NULL) {
            // Register parameters cannot be split across arbitrary chunks.
            // Require the whole allocation AND a free-space reserve before
            // sending any command bytes that would change hardware state.
            const uint32_t capabilities = MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL;
            const kct_esp_microcontrollers_adaptive_buffer_request request = {
                .preferred_bytes = length,
                .minimum_bytes = length,
                .alignment_bytes = 1u,
                .free_reserve_bytes = KCT_QSPI_INTERNAL_RESERVE_BYTES
            };
            size_t selected_bytes = 0u;
            esp_err_t result =
                kct_esp_microcontrollers_choose_adaptive_buffer_size(
                    heap_caps_get_free_size(capabilities),
                    heap_caps_get_largest_free_block(capabilities),
                    &request, &selected_bytes);

            if(result != ESP_OK) {
                return result;
            }

            dma_bytes = heap_caps_malloc(selected_bytes, capabilities);
            if(dma_bytes == NULL) {
                return ESP_ERR_NO_MEM;
            }
            buffer = dma_bytes;
        }
        memmove(buffer, bytes, length);
        data_transaction.tx_buffer = buffer;
    } else if(length != 0u) {
        data_transaction.flags = SPI_TRANS_USE_TXDATA;
        memcpy(data_transaction.tx_data, bytes, length);
    }
    data_transaction.length = length * 8u;

    spi_device_handle_t device = display->qspi_device;
    // NV3041A uses (prefix << 24) | (command << 8): 02 00 CMD 00,
    // or 32 00 3C 00 for four-lane pixel continuation.
    const uint8_t header[4] = {prefix, 0x00u, command, 0x00u};
    spi_transaction_t header_transaction = {0};
    header_transaction.flags = SPI_TRANS_USE_TXDATA |
        (length != 0u ? SPI_TRANS_CS_KEEP_ACTIVE : 0u);
    header_transaction.length = 32u;
    memcpy(header_transaction.tx_data, header, sizeof(header));

    // Keep the command and all parameters under a single bus lock and CS.
    esp_err_t operation_result = spi_device_acquire_bus(device, portMAX_DELAY);
    if(operation_result != ESP_OK) {
        if(dma_bytes != NULL) {
            heap_caps_free(dma_bytes);
        }
        return operation_result;
    }

    operation_result = spi_device_polling_transmit(device, &header_transaction);
    if(operation_result == ESP_OK && length != 0u) {
        operation_result = spi_device_polling_transmit(device,
            &data_transaction);
    }

    spi_device_release_bus(device);
    if(dma_bytes != NULL) {
        heap_caps_free(dma_bytes);
    }

    return operation_result;
}

esp_err_t kct_display_controllers_qspi_write_command(kct_display_controllers
    *display, uint8_t command,
                                    const uint8_t *data, size_t length)
{
    // Register writes fit one transaction: the command prefix and its data
    // share CS.
    return kct_display_controllers_qspi_transfer(display,
        KCT_QSPI_COMMAND_PREFIX, command, data,
        length);
}

/// @brief Pack native RGB565 into big-endian panel bytes in pixel pairs.
/// @details A pair is assembled once as a 32-bit value and written with
/// memcpy to preserve strict aliasing and alignment on all ESP32 targets.
/// The final odd pixel is handled independently for short transfers.
static void kct_qspi_convert_rgb565(uint8_t *destination,
    const uint16_t *source, size_t pixel_count)
{
    size_t index = 0u;
    for(; index + 1u < pixel_count; index += 2u) {
        const uint32_t packed = ((uint32_t)source[index] << 16u) |
            (uint32_t)source[index + 1u];
        // ESP32 and the supported host-test processors are little-endian.
        const uint32_t panel_order = __builtin_bswap32(packed);
        memcpy(destination + index * 2u, &panel_order,
            sizeof(panel_order));
    }
    if(index < pixel_count) {
        destination[index * 2u] = (uint8_t)(source[index] >> 8u);
        destination[index * 2u + 1u] = (uint8_t)source[index];
    }
}

/// @brief Queue two DMA chunks while retaining ownership of their storage.
/// @details Wait for the oldest transfer before writing into its buffer again.
/// All queued transactions are completed before the buffers can be released.
/// This function is called with the SPI bus already acquired, after the pixel
/// header was sent. The final chunk releases chip select.
static esp_err_t kct_display_controllers_qspi_queue_pixels(
        kct_display_controllers *display,
    const uint8_t *bytes, size_t length, bool fill, uint16_t pixel_colour,
    const uint16_t *host_pixels)
{
    spi_transaction_t transfers[2] = {{0}, {0}};
    size_t pending = 0u;
    size_t next_buffer = 0u;
    size_t offset = 0u;
    esp_err_t result = ESP_OK;
    const size_t capacity = display->qspi_dma_capacity_bytes;

    while(offset < length) {
        // Never overwrite a buffer while the SPI controller still reads it.
        if(pending == 2u) {
            spi_transaction_t *finished = NULL;
            result = spi_device_get_trans_result(display->qspi_device,
                &finished, portMAX_DELAY);
            if(result != ESP_OK) break;
            pending--;
        }
        size_t chunk = length - offset;
        if(chunk > capacity) chunk = capacity;
        uint8_t *destination = display->qspi_dma_buffers[next_buffer];
        if(host_pixels != NULL) {
            kct_qspi_convert_rgb565(destination,
                host_pixels + offset / 2u, chunk / 2u);
        } else if(!fill) {
            memcpy(destination, bytes + offset, chunk);
        } else if(offset == capacity) {
            destination[0] = (uint8_t)(pixel_colour >> 8u);
            destination[1] = (uint8_t)pixel_colour;
            // Copy the previously filled portion, doubling the filled
            // span each time rather than recalculating every pixel.
            for(size_t filled = 2u; filled < capacity;) {
                size_t copy = capacity - filled;
                if(copy > filled) copy = filled;
                memcpy(destination + filled, destination, copy);
                filled += copy;
            }
        }

        spi_transaction_t *transfer = &transfers[next_buffer];
        memset(transfer, 0, sizeof(*transfer));
        transfer->flags = SPI_TRANS_MODE_QIO |
            (offset + chunk < length ? SPI_TRANS_CS_KEEP_ACTIVE : 0u);
        transfer->length = chunk * 8u;
        transfer->tx_buffer = destination;
        result = spi_device_queue_trans(display->qspi_device, transfer,
            portMAX_DELAY);

        if(result != ESP_OK) {
            break;
        }

        pending++;
        offset += chunk;
        next_buffer = (next_buffer + 1u) % 2u;
    }

    // Even after failure, drain submitted work before releasing memory/bus.
    const bool partial_transfer = result != ESP_OK && offset > 0u;
    while(pending > 0u) {
        spi_transaction_t *finished = NULL;
        const esp_err_t finished_result = spi_device_get_trans_result(
            display->qspi_device, &finished, portMAX_DELAY);

        if(result == ESP_OK && finished_result != ESP_OK) {
            result = finished_result;
        }
    
        if(finished_result != ESP_OK) break;
        pending--;
    }

    if(partial_transfer && pending == 0u) {
        // A failed queue attempt can leave CS asserted by an earlier chunk.
        // Complete the stream with one neutral pixel to release the bus.
        // Preserve the original failure code for the application.
        spi_transaction_t end = {0};
        end.flags = SPI_TRANS_MODE_QIO;
        end.length = 16u;
        display->qspi_dma_buffers[0][0] = 0u;
        display->qspi_dma_buffers[0][1] = 0u;
        end.tx_buffer = display->qspi_dma_buffers[0];
        (void)spi_device_polling_transmit(display->qspi_device, &end);
    }

    return result;
}

/// @brief Stream an entire RGB565 write under one CS assertion.
/// @note Repeating the 0x3C header on every DMA block can restart or
///       misalign the NV3041A GRAM write. Each chunk continues the same stream.
static esp_err_t kct_display_controllers_qspi_stream_pixels(
        kct_display_controllers *display,
    const uint8_t *bytes, size_t length, bool fill, uint16_t pixel_colour,
    const uint16_t *host_pixels)
{
    if(display == NULL || display->qspi_device == NULL ||
        (length & 1u) != 0u || (!fill && length > 0u &&
        bytes == NULL && host_pixels == NULL)) {
        return ESP_ERR_INVALID_ARG;
    }

    if(length == 0u) {
        return ESP_OK;
    }

    // A borrowed DMA buffer keeps the original 512-byte synchronous path.
    // Otherwise, QSPI automatically reuses two DMA buffers. A board with
    // insufficient memory uses bounded temporary allocations as before.
    const bool fast_mode = display->qspi_fast_transfers_enabled &&
        display->qspi_scratch_buffer == NULL;
    const bool temporary_buffer = display->qspi_scratch_buffer == NULL && !fast_mode;
    uint8_t *buffer = fast_mode ? display->qspi_dma_buffers[0] :
        display->qspi_scratch_buffer;
    size_t buffer_bytes = fast_mode ? display->qspi_dma_capacity_bytes :
        KCT_QSPI_BORROWED_SCRATCH_BYTES;

    if(temporary_buffer) {
        // Small updates use small buffers. Larger areas prefer 8 KiB,
        // avoiding hundreds of unnecessary SPI transactions.
        // Round up only small requests; large streams retain the usual cap.
        const size_t wanted_bytes = length < KCT_QSPI_MINIMUM_CHUNK_BYTES ?
            KCT_QSPI_MINIMUM_CHUNK_BYTES : length;
        const size_t preferred_bytes = wanted_bytes < KCT_QSPI_CHUNK_BYTES ?
            ((wanted_bytes + KCT_QSPI_MINIMUM_CHUNK_BYTES - 1u) /
            KCT_QSPI_MINIMUM_CHUNK_BYTES) * KCT_QSPI_MINIMUM_CHUNK_BYTES :
            KCT_QSPI_CHUNK_BYTES;
        const uint32_t capabilities = MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL;
        const size_t minimum_bytes =
            length > KCT_QSPI_LARGE_TRANSFER_THRESHOLD_BYTES ?
            KCT_QSPI_LARGE_TRANSFER_MINIMUM_BYTES :
            KCT_QSPI_MINIMUM_CHUNK_BYTES;
        const kct_esp_microcontrollers_adaptive_buffer_request request = {
            .preferred_bytes = preferred_bytes,
            .minimum_bytes = minimum_bytes,
            .alignment_bytes = KCT_QSPI_MINIMUM_CHUNK_BYTES,
            .free_reserve_bytes = KCT_QSPI_INTERNAL_RESERVE_BYTES
        };
        esp_err_t result =
            kct_esp_microcontrollers_choose_adaptive_buffer_size(
                heap_caps_get_free_size(capabilities),
                heap_caps_get_largest_free_block(capabilities),
                &request, &buffer_bytes);
        if(result != ESP_OK) {
            return result;
        }

        // Heap measurements can be stale or fragmented. Try smaller valid
        // chunks rather than failing a transfer that needs very little RAM.
        while(buffer_bytes >= minimum_bytes) {
            buffer = heap_caps_malloc(buffer_bytes, capabilities);
            if(buffer != NULL) {
                break;
            }
            buffer_bytes /= 2u;
            buffer_bytes -= buffer_bytes % KCT_QSPI_MINIMUM_CHUNK_BYTES;
        }
        if(buffer == NULL) {
            return ESP_ERR_NO_MEM;
        }
    }

    if(fill) {
        for(size_t i = 0u; i < buffer_bytes; i += 2u) {
            buffer[i] = (pixel_colour >> 8u);
            buffer[i + 1u] = pixel_colour;
        }
    }

    spi_device_handle_t device = display->qspi_device;
    esp_err_t operation_result = spi_device_acquire_bus(device, portMAX_DELAY);
    if(operation_result != ESP_OK) {
        if(temporary_buffer) {
            heap_caps_free(buffer);
        }

        return operation_result;
    }

    // DBI quad-write header is sent on D0, with the following RGB565 data
    // transmitted on all four lanes. Keep CS asserted until the final byte.
    spi_transaction_t header = {0};
    // CO5300 starts a fresh RAMWR window (2C); the NV3041A path uses 3C.
    const uint8_t pixel_command = display->configuration.controller ==
        KCT_DISPLAY_CONTROLLERS_CONTROLLER_CO5300 ? 0x2Cu : 0x3Cu;
    const uint8_t prefix[4] = {KCT_QSPI_PIXEL_PREFIX, 0x00u, pixel_command,
        0x00u};
    header.flags = SPI_TRANS_USE_TXDATA | SPI_TRANS_CS_KEEP_ACTIVE;
    header.length = 32u;
    memcpy(header.tx_data, prefix, sizeof(prefix));

    operation_result = spi_device_polling_transmit(device, &header);
    if(operation_result == ESP_OK && fast_mode && length > buffer_bytes &&
        display->qspi_dma_buffers[1] != NULL) {
        // The header has finished before any interrupt-driven transactions
        // enter the queue. Do not mix polling and pending queue operations.
        operation_result = kct_display_controllers_qspi_queue_pixels(display,
            bytes, length, fill, pixel_colour,
            host_pixels);
        spi_device_release_bus(device);

        return operation_result;
    }

    size_t offset = 0u;
    while(operation_result == ESP_OK && offset < length) {
        size_t chunk = length - offset;
        if(chunk > buffer_bytes) chunk = buffer_bytes;
        if(host_pixels != NULL) {
            // LVGL stores RGB565 in native byte order. The panel expects
            // the most significant colour byte first on the QSPI bus.
            kct_qspi_convert_rgb565(buffer,
                host_pixels + offset / 2u, chunk / 2u);
        } else if(!fill) {
            memcpy(buffer, bytes + offset, chunk);
        }

        spi_transaction_t data = {0};
        data.flags = SPI_TRANS_MODE_QIO |
            (offset + chunk < length ? SPI_TRANS_CS_KEEP_ACTIVE : 0u);
        data.length = chunk * 8u;
        data.tx_buffer = buffer;
        operation_result = spi_device_polling_transmit(device, &data);
        offset += chunk;
    }

    spi_device_release_bus(device);
    if(temporary_buffer) {
        heap_caps_free(buffer);
    }

    return operation_result;
}

esp_err_t kct_display_controllers_qspi_write_data(
        kct_display_controllers *display,
    const uint8_t *data, size_t length)
{
    return kct_display_controllers_qspi_stream_pixels(display, data, length,
        false, 0u, NULL);
}

esp_err_t kct_display_controllers_qspi_fill_pixels(
        kct_display_controllers *display,
    uint16_t pixel_colour, uint32_t pixels)
{
    size_t bytes;
    if(__builtin_mul_overflow((size_t)pixels, (size_t)2u, &bytes)) {
        return ESP_ERR_INVALID_ARG;
    }

    return kct_display_controllers_qspi_stream_pixels(display, NULL,
        bytes, true,
        pixel_colour, NULL);
}

/// @brief Transfer native RGB565 pixel values without splitting chip select.
esp_err_t kct_display_controllers_qspi_write_rgb565(
    kct_display_controllers *display, const uint16_t *pixels, size_t count)
{
    if(pixels == NULL || count > SIZE_MAX / 2u) {
        return ESP_ERR_INVALID_ARG;
    }

    return kct_display_controllers_qspi_stream_pixels(display, NULL,
        count * 2u, false, 0u,
        pixels);
}

/// @brief Acquire this transport's GPIO lines and optional bus resources.
esp_err_t kct_display_controllers_qspi_initialize(
    kct_display_controllers *display)
{
    // Reset and backlight pins are configured before the bus can send data.
    esp_err_t operation_result;
    if(display->configuration.reset_gpio_number != GPIO_NUM_NC) {
        operation_result = gpio_set_direction(
            display->configuration.reset_gpio_number, GPIO_MODE_OUTPUT);
        if(operation_result != ESP_OK) {
            return operation_result;
        }
        operation_result = gpio_set_level(
            display->configuration.reset_gpio_number, 1);
        if(operation_result != ESP_OK) {
            return operation_result;
        }
    }

    if(display->configuration.backlight_gpio_configured) {
        operation_result = gpio_set_direction(
            display->configuration.backlight_gpio_number, GPIO_MODE_OUTPUT);
        if(operation_result != ESP_OK) {
            return operation_result;
        }
        // Keep the screen dark until startup commands have completed.
        operation_result = gpio_set_level(
            display->configuration.backlight_gpio_number,
            1u - display->configuration.backlight_active_level);
        if(operation_result != ESP_OK) {
            return operation_result;
        }
    }

    return kct_display_controllers_qspi_open_bus(display);
}

/// @brief Release the transport and leave the backlight disabled.
esp_err_t kct_display_controllers_qspi_deinitialize(
    kct_display_controllers *display)
{
    esp_err_t first_error = ESP_OK;

    // Keep the backlight off even after bus teardown. Resetting the
    // backlight pin would leave some panels with a floating enable signal.
    if(display->configuration.backlight_gpio_configured) {
        esp_err_t operation_result = gpio_set_level(
            display->configuration.backlight_gpio_number,
            1u - display->configuration.backlight_active_level);
        if(operation_result != ESP_OK) {
            first_error = operation_result;
        }
    }

    esp_err_t operation_result =
        kct_display_controllers_qspi_close_bus(display);
    if(operation_result != ESP_OK && first_error == ESP_OK) {
        first_error = operation_result;
    }

    if(display->configuration.reset_gpio_number != GPIO_NUM_NC) {
        operation_result = gpio_reset_pin(
            display->configuration.reset_gpio_number);
        if(operation_result != ESP_OK && first_error == ESP_OK) {
            first_error = operation_result;
        }
    }

    return first_error;
}

esp_err_t kct_display_controllers_qspi_async_validate(kct_display_controllers *display,
    const uint8_t *wire_pixels, size_t wire_bytes)
{
    if(!KCT_DISPLAY_NATIVE_ASYNC) return ESP_ERR_NOT_SUPPORTED;
    if(display->qspi_device == NULL) return ESP_ERR_INVALID_STATE;
    if(wire_bytes == 0u || wire_bytes > KCT_QSPI_CHUNK_BYTES || (wire_bytes & 3u) != 0u) {
        return ESP_ERR_INVALID_SIZE;
    }
    if(wire_pixels == NULL || ((uintptr_t)wire_pixels & 3u) != 0u ||
        !esp_ptr_dma_capable(wire_pixels) || !esp_ptr_dma_capable(wire_pixels + wire_bytes - 1u)) {
        return ESP_ERR_INVALID_ARG;
    }
    return ESP_OK;
}

esp_err_t kct_display_controllers_qspi_async_submit(kct_display_controllers *display,
    const uint8_t *wire_pixels, size_t wire_bytes, kct_display_controllers_transfer *transfer)
{
    // One hardware transaction sends the header on D0 then pixels on D0-D3. No bus lease or
    // CS_KEEP_ACTIVE is needed, so a failed queue admission cannot strand an asserted CS.
    transfer->transaction = (spi_transaction_ext_t){
        .base = {
            .flags = SPI_TRANS_MODE_QIO | SPI_TRANS_VARIABLE_CMD | SPI_TRANS_VARIABLE_ADDR |
                SPI_TRANS_DMA_BUFFER_ALIGN_MANUAL,
            .cmd = KCT_QSPI_PIXEL_PREFIX,
            .addr = display->configuration.controller == KCT_DISPLAY_CONTROLLERS_CONTROLLER_CO5300
                ? 0x002C00u : 0x003C00u,
            .length = wire_bytes * 8u,
            .tx_buffer = wire_pixels
        },
        .command_bits = 8u,
        .address_bits = 24u
    };
    esp_err_t result = spi_device_queue_trans(display->qspi_device,
        &transfer->transaction.base, 0u);
    if(result == ESP_OK) display->async_transfer = transfer;
    else transfer->transaction = (spi_transaction_ext_t){0};
    return result;
}

esp_err_t kct_display_controllers_qspi_async_wait(kct_display_controllers *display,
    TickType_t timeout_ticks)
{
    spi_transaction_t *finished = NULL;
    esp_err_t result = spi_device_get_trans_result(display->qspi_device, &finished, timeout_ticks);
    if(result != ESP_OK) return result;
    if(finished != &display->async_transfer->transaction.base) return ESP_ERR_INVALID_STATE;
    display->async_transfer->transaction = (spi_transaction_ext_t){0};
    display->async_transfer = NULL;
    return ESP_OK;
}

// End of file.
