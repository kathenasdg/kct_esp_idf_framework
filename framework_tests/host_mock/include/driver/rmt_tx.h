///
/// @file rmt_tx.h
///
/// @brief Typed RMT test doubles for hardware pulse generation.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once
// This reduced RMT contract is sufficient to track channel, encoder and pulse
// ownership on success and injected errors.

#include <stddef.h>
#include <stdint.h>

#include "driver/gpio.h"

struct kct_host_rmt_channel;
struct kct_host_rmt_encoder;
typedef struct kct_host_rmt_channel *rmt_channel_handle_t;
typedef struct kct_host_rmt_encoder *rmt_encoder_handle_t;

typedef enum { RMT_CLK_SRC_DEFAULT = 0 } rmt_clock_source_t;

typedef struct {
    gpio_num_t gpio_num;
    rmt_clock_source_t clk_src;
    unsigned int resolution_hz;
    size_t mem_block_symbols;
    size_t trans_queue_depth;
} rmt_tx_channel_config_t;

// Match ESP-IDF 6.1: this configuration has no members.
// Keep it empty so the host test catches invalid {0} initialisers.
typedef struct {
} rmt_copy_encoder_config_t;
typedef struct {
    uint16_t duration0;
    uint16_t duration1;
    uint8_t level0;
    uint8_t level1;
} rmt_symbol_word_t;
typedef struct {
    int loop_count;
    struct {
        unsigned int eot_level;
        unsigned int queue_nonblocking;
    } flags;
} rmt_transmit_config_t;

typedef struct kct_host_rmt_sync *rmt_sync_manager_handle_t;
typedef struct {
    const rmt_channel_handle_t *tx_channel_array;
    size_t array_size;
} rmt_sync_manager_config_t;
esp_err_t rmt_new_sync_manager(const rmt_sync_manager_config_t *config,
    rmt_sync_manager_handle_t *manager);
esp_err_t rmt_sync_reset(rmt_sync_manager_handle_t manager);
esp_err_t rmt_del_sync_manager(rmt_sync_manager_handle_t manager);

esp_err_t rmt_new_tx_channel(const rmt_tx_channel_config_t *config,
    rmt_channel_handle_t *channel);
esp_err_t rmt_new_copy_encoder(const rmt_copy_encoder_config_t *config,
    rmt_encoder_handle_t *encoder);
esp_err_t rmt_enable(rmt_channel_handle_t channel);
esp_err_t rmt_transmit(rmt_channel_handle_t channel,
    rmt_encoder_handle_t encoder, const rmt_symbol_word_t *symbol,
    size_t length, const rmt_transmit_config_t *config);
esp_err_t rmt_tx_wait_all_done(rmt_channel_handle_t channel, int timeout_milliseconds);
esp_err_t rmt_disable(rmt_channel_handle_t channel);
esp_err_t rmt_del_encoder(rmt_encoder_handle_t encoder);
esp_err_t rmt_del_channel(rmt_channel_handle_t channel);

// End of file.
