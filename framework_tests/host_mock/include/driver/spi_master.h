///
/// @file spi_master.h
///
/// @brief Host SPI master declarations for NV3041A QSPI transfer and cleanup
/// tests.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once
// Flags and transaction storage match the fields inspected by the host SPI
// mock. Queued buffers must remain valid until collection.

#include <stdint.h>
#include <stddef.h>

#include "esp_err.h"

/// @brief Host-side SPI host identifier and typed device handle.
typedef int spi_host_device_t;
typedef struct kct_mock_spi_device *spi_device_handle_t;

/// @brief Transaction flags and host constants needed to verify QSPI framing.
/// @details The transfer mock asserts that register parameters are single-line,
/// whereas RGB565 pixel writes use quad I/O and preserve chip select.
enum {
    SPI2_HOST = 1,
    SPI3_HOST = 2,
    SPI_HOST_MAX = 3,
    SPI_DMA_CH_AUTO = 3,
    SPI_DEVICE_HALFDUPLEX = 4u,
    SPI_TRANS_MODE_QIO = 0x0001u,
    SPI_TRANS_CS_KEEP_ACTIVE = 0x0002u,
    SPI_TRANS_USE_TXDATA = 0x0004u
};

/// @brief Only configuration fields and inline payload storage read by the
/// NV3041A mock are represented; this is not the full ESP-IDF SPI API.
typedef struct {
    int mosi_io_num, miso_io_num, sclk_io_num, quadwp_io_num, quadhd_io_num;
    int max_transfer_sz;
} spi_bus_config_t;

typedef struct {
    int clock_speed_hz, mode, spics_io_num, queue_size, command_bits;
    uint32_t flags;
} spi_device_interface_config_t;

typedef struct {
    uint32_t flags;
    size_t length;
    const uint8_t *tx_buffer;
    uint8_t tx_data[4];
} spi_transaction_t;

/// @brief Model SPI bus/device ownership and frame transmit behaviour.
/// @details The mock can inject initialization and transaction failures to
/// verify that the framework unwinds acquired resources on error.
esp_err_t spi_bus_initialize(spi_host_device_t host, const spi_bus_config_t
    *config, int dma);
esp_err_t spi_bus_add_device(spi_host_device_t host,
    const spi_device_interface_config_t *config,
                             spi_device_handle_t *ret_handle);
esp_err_t spi_bus_remove_device(spi_device_handle_t handle);
esp_err_t spi_bus_free(spi_host_device_t host);
esp_err_t spi_device_acquire_bus(spi_device_handle_t handle, uint32_t ticks);
void spi_device_release_bus(spi_device_handle_t handle);
esp_err_t spi_device_polling_transmit(spi_device_handle_t handle,
    spi_transaction_t *transaction);
/// @brief Model the interrupt-driven SPI queue, preserving transfer lifetime.
esp_err_t spi_device_queue_trans(spi_device_handle_t handle,
    spi_transaction_t *transaction, uint32_t ticks);
esp_err_t spi_device_get_trans_result(spi_device_handle_t handle,
    spi_transaction_t **transaction, uint32_t ticks);

// End of file.
