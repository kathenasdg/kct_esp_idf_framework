///
/// @file i2s_std.h
///
/// @brief Host mock of the ESP-IDF standard I2S channel API.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "driver/gpio.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"

/// @brief Treat channel handles as opaque, as the real driver does.
typedef struct kct_test_i2s_channel *i2s_chan_handle_t;

enum {
    I2S_ROLE_MASTER = 0,
    I2S_DATA_BIT_WIDTH_16BIT = 16,
    I2S_DATA_BIT_WIDTH_32BIT = 32,
    I2S_SLOT_MODE_MONO = 1,
    I2S_SLOT_MODE_STEREO = 2,
    I2S_GPIO_UNUSED = -1
};

typedef struct {
    int id;
    int role;
    uint32_t dma_desc_num;
    uint32_t dma_frame_num;
    bool auto_clear_after_cb;
} i2s_chan_config_t;

typedef struct {
    uint32_t sample_rate_hz;
} i2s_std_clk_config_t;

typedef struct {
    int data_bit_width;
    int slot_mode;
} i2s_std_slot_config_t;

typedef struct {
    gpio_num_t mclk;
    gpio_num_t bclk;
    gpio_num_t ws;
    gpio_num_t dout;
    gpio_num_t din;
    struct {
        bool mclk_inv;
        bool bclk_inv;
        bool ws_inv;
    } invert_flags;
} i2s_std_gpio_config_t;

typedef struct {
    i2s_std_clk_config_t clk_cfg;
    i2s_std_slot_config_t slot_cfg;
    i2s_std_gpio_config_t gpio_cfg;
} i2s_std_config_t;

/// @brief Substitute typed pure functions for ESP-IDF configuration macros.
static inline i2s_chan_config_t I2S_CHANNEL_DEFAULT_CONFIG(int id,
    int role)
{
    return (i2s_chan_config_t){.id = id, .role = role,
        .dma_desc_num = 6u, .dma_frame_num = 240u};
}

static inline i2s_std_clk_config_t I2S_STD_CLK_DEFAULT_CONFIG(uint32_t rate)
{
    return (i2s_std_clk_config_t){rate};
}

static inline i2s_std_slot_config_t I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(
    int width, int mode)
{
    return (i2s_std_slot_config_t){width, mode};
}

/// @brief Declare the real driver entry points for failure injection.
esp_err_t i2s_new_channel(const i2s_chan_config_t *configuration,
    i2s_chan_handle_t *transmit, i2s_chan_handle_t *receive);
esp_err_t i2s_channel_init_std_mode(i2s_chan_handle_t channel,
    const i2s_std_config_t *configuration);
esp_err_t i2s_channel_enable(i2s_chan_handle_t channel);
esp_err_t i2s_channel_disable(i2s_chan_handle_t channel);
esp_err_t i2s_del_channel(i2s_chan_handle_t channel);
esp_err_t i2s_channel_write(i2s_chan_handle_t channel,
    const uint8_t *samples, size_t bytes, size_t *written, TickType_t ticks);
esp_err_t i2s_channel_read(i2s_chan_handle_t channel,
    uint8_t *samples, size_t bytes, size_t *read_bytes, TickType_t ticks);

// End of file.
