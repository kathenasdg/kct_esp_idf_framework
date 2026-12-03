///
/// @file kct_display_controllers_spi.c
///
/// @brief Hardware four-pin display SPI for ST7796S panels.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

// Four pins drive a write-only display: clock, MOSI, CS and D/C.
// Reset and backlight are optional separate controls. SPI mode 0 is used.
// SPI2 or SPI3 is owned by this display until successful deinitialisation.

#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_heap_caps.h"
#include "esp_memory_utils.h"

#include "kct_resource_configuration.h"
#include "kct_display_controllers_spi.h"
#include "kct_esp_microcontrollers.h"


_Static_assert(KCT_SPI_CHUNK_BYTES >= 64u &&
    KCT_SPI_CHUNK_BYTES % 4u == 0u, "Invalid SPI chunk size");

enum {
    KCT_SPI_MINIMUM_BYTES = 4,
    KCT_SPI_LARGE_MINIMUM_BYTES = 64,
    KCT_SPI_MEMORY_RESERVE_BYTES = 2048,
    KCT_SPI_YIELD_EVERY_BYTES = 16384
};

/// @brief Choose the hardware host requested by the display configuration.
static spi_host_device_t kct_display_controllers_spi_select_host(
        const kct_display_controllers *display)
{
    return display->configuration.qspi_host == 2u ? SPI3_HOST : SPI2_HOST;
}

/// @brief Claim SPI hardware and register one write-only display device.
/// @brief Claim the four-wire SPI bus and attach this display device.
static esp_err_t kct_display_controllers_spi_open_bus(
        kct_display_controllers *display)
{
    if(display == NULL || display->configuration.qspi_host > 2u) {
        return ESP_ERR_INVALID_ARG;
    }

    spi_bus_config_t bus = {
        .mosi_io_num = display->configuration.data_gpio_number,
        .miso_io_num = -1,
        .sclk_io_num = display->configuration.clock_gpio_number,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = KCT_SPI_CHUNK_BYTES
    };

    spi_device_interface_config_t device = {
        .clock_speed_hz = display->configuration.qspi_clock_frequency_hertz,
        .mode = 0,
        .spics_io_num = display->configuration.chip_select_gpio_number,
        .queue_size = 1,
        .flags = SPI_DEVICE_HALFDUPLEX
    };

    esp_err_t result =
        spi_bus_initialize(kct_display_controllers_spi_select_host(display),
        &bus,
        SPI_DMA_CH_AUTO);

    if(result != ESP_OK) {
        return result;
    }
    display->qspi_bus_owned = true;

    // Keep bus ownership if device creation fails. Shutdown can retry.
    return spi_bus_add_device(kct_display_controllers_spi_select_host(display),
        &device,
        &display->qspi_device);
}

/// @brief Release the device first, then the SPI bus it owns.
/// @brief Remove the display device before freeing its SPI bus.
static esp_err_t kct_display_controllers_spi_close_bus(
        kct_display_controllers *display)
{
    if(display == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if(display->qspi_device != NULL) {
        esp_err_t result = spi_bus_remove_device(display->qspi_device);
        if(result != ESP_OK) {
            return result;
        }
        display->qspi_device = NULL;
    }

    if(display->qspi_bus_owned) {
        esp_err_t result =
            spi_bus_free(kct_display_controllers_spi_select_host(display));
        if(result != ESP_OK) {
            return result;
        }
        display->qspi_bus_owned = false;
    }

    return ESP_OK;
}

/// @brief Allocate only one bounded DMA buffer before beginning a transfer.
/// @note Short payloads use the SPI driver's inline byte storage instead.
static esp_err_t kct_display_controllers_spi_prepare_buffer(
    kct_display_controllers *display, size_t length,
        uint8_t **buffer,
    size_t *capacity)
{
    *buffer = NULL;
    *capacity = 0u;
    if(length <= 4u) {
        return ESP_OK;
    }

    if(KCT_SPI_REUSE_BUFFER && display->qspi_dma_buffers[0] != NULL) {
        *buffer = display->qspi_dma_buffers[0];
        *capacity = display->qspi_dma_capacity_bytes;
        return ESP_OK;
    }
    const uint32_t capabilities = MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA;
    const size_t preferred = KCT_SPI_REUSE_BUFFER ? KCT_SPI_CHUNK_BYTES :
        (length < KCT_SPI_CHUNK_BYTES ? length : KCT_SPI_CHUNK_BYTES);
    const size_t minimum = length > KCT_SPI_CHUNK_BYTES ?
        KCT_SPI_LARGE_MINIMUM_BYTES : KCT_SPI_MINIMUM_BYTES;
    const kct_esp_microcontrollers_adaptive_buffer_request request = {
        .preferred_bytes = preferred,
        .minimum_bytes = minimum,
        .alignment_bytes = KCT_SPI_MINIMUM_BYTES,
        .free_reserve_bytes = KCT_SPI_MEMORY_RESERVE_BYTES
    };

    esp_err_t result = kct_esp_microcontrollers_choose_adaptive_buffer_size(
        heap_caps_get_free_size(capabilities),
        heap_caps_get_largest_free_block(capabilities), &request, capacity);

    if(result != ESP_OK) {
        return result;
    }

    while(*capacity >= minimum) {
        *buffer = heap_caps_malloc(*capacity, capabilities);
        if(*buffer != NULL) {
            if(KCT_SPI_REUSE_BUFFER && *capacity >= 64u) {
                display->qspi_dma_buffers[0] = *buffer;
                display->qspi_dma_capacity_bytes = *capacity;
            }
            return ESP_OK;
        }
        *capacity /= 2u;
        *capacity -= *capacity % KCT_SPI_MINIMUM_BYTES;
    }

    return ESP_ERR_NO_MEM;
}

/// @brief Send bytes with CS held until the last chunk.
/// @note The SPI bus must already be acquired by this task.
static esp_err_t kct_display_controllers_spi_send_locked(
        kct_display_controllers *display,
    const uint8_t *bytes, size_t length, bool fill, uint16_t colour,
    uint8_t *buffer, size_t capacity, const uint16_t *pixels)
{
    size_t offset = 0u;
    size_t bytes_since_yield = 0u;
    if(fill && buffer != NULL) {
        for(size_t i = 0u; i < capacity; i += 2u) {
            buffer[i] = (uint8_t)(colour >> 8u);
            buffer[i + 1u] = (uint8_t)colour;
        }
    }
    while(offset < length) {
        size_t chunk = length - offset;
        if(chunk > 4u && chunk > capacity) {
            chunk = capacity;
        }
        spi_transaction_t transaction = {0};
        transaction.length = chunk * 8u;
        if(offset + chunk < length) {
            transaction.flags = SPI_TRANS_CS_KEEP_ACTIVE;
        }

        if(chunk <= sizeof(transaction.tx_data)) {
            transaction.flags |= SPI_TRANS_USE_TXDATA;
            for(size_t i = 0u; i < chunk; i++) {
                transaction.tx_data[i] = fill ?
                    ((offset + i) & 1u ? (uint8_t)colour :
                    (uint8_t)(colour >> 8u)) : pixels != NULL ?
                    (uint8_t)(pixels[(offset + i) / 2u] >>
                        (((offset + i) & 1u) ? 0u : 8u)) :
                    bytes[offset + i];
            }
        } else {
            if(pixels != NULL) {
                size_t i = 0u;
                for(; i + 4u <= chunk; i += 4u) {
                    const size_t pos = (offset + i) / 2u;
                    const uint32_t packed = ((uint32_t)pixels[pos] << 16u) |
                        pixels[pos + 1u];
                    const uint32_t wire = __builtin_bswap32(packed);
                    memcpy(buffer + i, &wire, sizeof(wire));
                }
                if(i < chunk) {
                    const uint16_t tail = pixels[(offset + i) / 2u];
                    buffer[i] = (uint8_t)(tail >> 8u);
                    buffer[i + 1u] = (uint8_t)tail;
                }
            } else if(!fill) {
                memcpy(buffer, bytes + offset, chunk);
            }
            transaction.tx_buffer = buffer;
        }
        esp_err_t result = spi_device_polling_transmit(
            display->qspi_device, &transaction);
        if(result != ESP_OK) {
            return result;
        }
        offset += chunk;
        bytes_since_yield += chunk;
        if(offset < length && bytes_since_yield >= KCT_SPI_YIELD_EVERY_BYTES) {
            bytes_since_yield = 0u;
            vTaskDelay(1u);
        }
    }

    return ESP_OK;
}

/// @brief Send one command and its optional payload while CS stays asserted.
esp_err_t kct_display_controllers_spi_write_command(
    kct_display_controllers *display, uint8_t command,
    const uint8_t *data, size_t length)
{
    if(display == NULL || display->qspi_device == NULL ||
        (length > 0u && data == NULL)) {
        return ESP_ERR_INVALID_ARG;
    }

    uint8_t *buffer = NULL;
    size_t capacity = 0u;
    esp_err_t result = kct_display_controllers_spi_prepare_buffer(display,
        length, &buffer, &capacity);
    if(result != ESP_OK) {
        return result;
    }

    result = spi_device_acquire_bus(display->qspi_device, portMAX_DELAY);
    if(result == ESP_OK) {
        result = gpio_set_level(display->configuration.data_command_gpio_number,
            0);
        if(result == ESP_OK) {
            spi_transaction_t transaction = {0};
            transaction.flags = SPI_TRANS_USE_TXDATA |
                (length > 0u ? SPI_TRANS_CS_KEEP_ACTIVE : 0u);
            transaction.length = 8u;
            transaction.tx_data[0] = command;
            result = spi_device_polling_transmit(display->qspi_device,
                &transaction);
        }

        if(result == ESP_OK && length > 0u) {
            result = gpio_set_level(
                display->configuration.data_command_gpio_number, 1);
            if(result == ESP_OK) {
                result = kct_display_controllers_spi_send_locked(display, data,
                    length, false, 0u,
                    buffer, capacity, NULL);
            }
        }

        spi_device_release_bus(display->qspi_device);
    }

    if(buffer != NULL && buffer != display->qspi_dma_buffers[0]) {
        heap_caps_free(buffer);
    }

    return result;
}

/// @brief Write raw data or pixels after a previous display command.
static esp_err_t kct_spi_data_or_fill(kct_display_controllers *display,
    const uint8_t *data, size_t length, bool fill, uint16_t colour,
    const uint16_t *pixels)
{
    if(display == NULL || display->qspi_device == NULL ||
        (!fill && length > 0u && data == NULL && pixels == NULL)) {
        return ESP_ERR_INVALID_ARG;
    }

    if(length == 0u) {
        return ESP_OK;
    }

    uint8_t *buffer = NULL;
    size_t capacity = 0u;
    esp_err_t result = kct_display_controllers_spi_prepare_buffer(display,
        length, &buffer, &capacity);
    if(result != ESP_OK) {
        return result;
    }

    result = spi_device_acquire_bus(display->qspi_device, portMAX_DELAY);
    if(result == ESP_OK) {
        result = gpio_set_level(display->configuration.data_command_gpio_number,
            1);
        if(result == ESP_OK) {
            result = kct_display_controllers_spi_send_locked(display, data,
                length, fill, colour,
                buffer, capacity, pixels);
        }
        spi_device_release_bus(display->qspi_device);
    }

    if(buffer != NULL && buffer != display->qspi_dma_buffers[0]) {
        heap_caps_free(buffer);
    }

    return result;
}

esp_err_t kct_display_controllers_spi_write_data(
    kct_display_controllers *display, const uint8_t *data, size_t length)
{
    return kct_spi_data_or_fill(display, data, length, false, 0u, NULL);
}

esp_err_t kct_display_controllers_spi_fill_pixels(
    kct_display_controllers *display, uint16_t colour, uint32_t pixels)
{
    if((uint64_t)pixels * 2u > SIZE_MAX) {
        return ESP_ERR_INVALID_ARG;
    }
    return kct_spi_data_or_fill(display, NULL, (size_t)pixels * 2u,
        true, colour, NULL);
}

esp_err_t kct_display_controllers_spi_write_rgb565(
    kct_display_controllers *display, const uint16_t *pixels, size_t count)
{
    if(pixels == NULL || count > SIZE_MAX / 2u) {
        return ESP_ERR_INVALID_ARG;
    }
    return kct_spi_data_or_fill(display, NULL, count * 2u, false, 0u, pixels);
}

/// @brief Acquire this transport's GPIO lines and optional bus resources.
esp_err_t kct_display_controllers_spi_initialize(
    kct_display_controllers *display)
{
    // The D/C line must start in data mode before attaching the SPI device.
    esp_err_t operation_result = gpio_set_direction(
        display->configuration.data_command_gpio_number, GPIO_MODE_OUTPUT);
    if(operation_result != ESP_OK) {
        return operation_result;
    }
    operation_result = gpio_set_level(
        display->configuration.data_command_gpio_number, 1);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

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
        // Startup leaves the backlight inactive until explicitly enabled.
        operation_result = gpio_set_level(
            display->configuration.backlight_gpio_number,
            1u - display->configuration.backlight_active_level);
        if(operation_result != ESP_OK) {
            return operation_result;
        }
    }

    return kct_display_controllers_spi_open_bus(display);
}

/// @brief Release the transport and leave the backlight disabled.
esp_err_t kct_display_controllers_spi_deinitialize(
    kct_display_controllers *display)
{
    esp_err_t first_error = ESP_OK;
    if(display->configuration.backlight_gpio_configured) {
        esp_err_t operation_result = gpio_set_level(
            display->configuration.backlight_gpio_number,
            1u - display->configuration.backlight_active_level);
        if(operation_result != ESP_OK) {
            first_error = operation_result;
        }
    }

    // Release the SPI device and bus before returning serial-control GPIOs
    // to their reset state. A bus error is a fatal cleanup failure.
    esp_err_t operation_result =
        kct_display_controllers_spi_close_bus(display);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    if(display->qspi_dma_buffers[0] != NULL) {
        heap_caps_free(display->qspi_dma_buffers[0]);
        display->qspi_dma_buffers[0] = NULL;
        display->qspi_dma_capacity_bytes = 0u;
    }

    const gpio_num_t owned_gpio_numbers[] = {
        display->configuration.data_command_gpio_number,
        display->configuration.reset_gpio_number,
        display->configuration.backlight_gpio_configured ?
            display->configuration.backlight_gpio_number : GPIO_NUM_NC
    };

    for(size_t pin_index = 0u; pin_index <
        sizeof(owned_gpio_numbers) / sizeof(owned_gpio_numbers[0]);
        pin_index++) {
        if(owned_gpio_numbers[pin_index] == GPIO_NUM_NC) {
            continue;
        }
        operation_result = gpio_reset_pin(owned_gpio_numbers[pin_index]);
        if(operation_result != ESP_OK && first_error == ESP_OK) {
            first_error = operation_result;
        }
    }

    return first_error;
}

esp_err_t kct_display_controllers_spi_async_validate(kct_display_controllers *display,
    const uint8_t *wire_pixels, size_t wire_bytes)
{
    if(!KCT_DISPLAY_NATIVE_ASYNC) return ESP_ERR_NOT_SUPPORTED;
    if(display->qspi_device == NULL) return ESP_ERR_INVALID_STATE;
    if(wire_bytes == 0u || wire_bytes > KCT_SPI_CHUNK_BYTES || (wire_bytes & 3u) != 0u) {
        return ESP_ERR_INVALID_SIZE;
    }
    if(wire_pixels == NULL || ((uintptr_t)wire_pixels & 3u) != 0u ||
        !esp_ptr_dma_capable(wire_pixels) || !esp_ptr_dma_capable(wire_pixels + wire_bytes - 1u)) {
        return ESP_ERR_INVALID_ARG;
    }
    return ESP_OK;
}

esp_err_t kct_display_controllers_spi_async_submit(kct_display_controllers *display,
    const uint8_t *wire_pixels, size_t wire_bytes, kct_display_controllers_transfer *transfer)
{
    // RAMWR has completed with CS released, as in the synchronous drawing path.
    // Keep D/C high until the queued payload is collected under the public API lock.
    esp_err_t result = gpio_set_level(display->configuration.data_command_gpio_number, 1);
    if(result != ESP_OK) {
        return result;
    }
    transfer->transaction = (spi_transaction_ext_t){
        .base = {
            .flags = SPI_TRANS_DMA_BUFFER_ALIGN_MANUAL,
            .length = wire_bytes * 8u,
            .tx_buffer = wire_pixels
        }
    };
    result = spi_device_queue_trans(display->qspi_device, &transfer->transaction.base, 0u);
    if(result == ESP_OK) {
        display->async_transfer = transfer;
    } else {
        transfer->transaction = (spi_transaction_ext_t){0};
    }
    return result;
}

esp_err_t kct_display_controllers_spi_async_wait(kct_display_controllers *display,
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
