///
/// @file i2c_master.h
///
/// @brief Host-only I2C master types and declarations used by touch-controller
/// tests.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once
// The opaque bus/device handles are supplied by each test. Keep only the API
// surface used by the controllers under test.

#include <stddef.h>
#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

/// @brief Opaque host bus/device handles, backed by local test fixtures.
typedef struct kct_host_i2c_bus *i2c_master_bus_handle_t;
typedef struct kct_host_i2c_device *i2c_master_dev_handle_t;

/// @brief Configuration fields exercised by the profile-based I2C master bus
/// setup.
typedef enum { I2C_NUM_0 = 0, I2C_NUM_1 = 1 } i2c_port_num_t;
typedef enum { I2C_CLK_SRC_DEFAULT = 0 } i2c_clock_source_t;

typedef struct {
    i2c_port_num_t i2c_port;
    int sda_io_num;
    int scl_io_num;
    i2c_clock_source_t clk_source;
    uint8_t glitch_ignore_cnt;
    struct {
        bool enable_internal_pullup;
    } flags;
} i2c_master_bus_config_t;

esp_err_t i2c_new_master_bus(const i2c_master_bus_config_t *config,
    i2c_master_bus_handle_t *bus);
esp_err_t i2c_del_master_bus(i2c_master_bus_handle_t bus);

/// @brief Only seven-bit I2C addressing is required for the test controllers.
typedef enum { I2C_ADDR_BIT_LEN_7 = 0 } i2c_addr_bit_len_t;

/// @brief Device address and bus speed supplied by the touch stack.
typedef struct {
    i2c_addr_bit_len_t dev_addr_length;
    uint16_t device_address;
    uint32_t scl_speed_hz;
} i2c_device_config_t;

/// @brief Probe test addresses, including GT911 profile and FT6336U address
/// selection.
esp_err_t i2c_master_probe(i2c_master_bus_handle_t bus, uint16_t address,
    int timeout_milliseconds);

/// @brief Create and release mock I2C device handles without hardware side
/// effects.
esp_err_t i2c_master_bus_add_device(i2c_master_bus_handle_t bus,
    const i2c_device_config_t *config, i2c_master_dev_handle_t *device);
esp_err_t i2c_master_bus_rm_device(i2c_master_dev_handle_t device);

/// @brief Forward register writes to the test double; no physical I2C transfer
/// occurs.
esp_err_t i2c_master_transmit(i2c_master_dev_handle_t device,
    const uint8_t *buffer, size_t length, int timeout_milliseconds);

/// @brief Return deterministic registers for generic and FT6336U touch tests.
esp_err_t i2c_master_transmit_receive(i2c_master_dev_handle_t device,
    const uint8_t *transmit, size_t transmit_length,
    uint8_t *receive, size_t receive_length, int timeout_milliseconds);

// End of file.
