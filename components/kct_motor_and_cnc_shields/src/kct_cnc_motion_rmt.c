///
/// @file kct_cnc_motion_rmt.c
///
/// @brief Optional hardware-timed one-axis STEP pulses with limit checks.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include "driver/gpio.h"
#include "driver/rmt_tx.h"

#include "kct_cnc_motion.h"

/// @brief Read the STEP pin without copying the shield configuration.
static gpio_num_t kct_cnc_rmt_step_pin(const kct_cnc_motion *motion,
    kct_cnc_axis axis)
{
    switch(axis) {
        case KCT_CNC_AXIS_X:
            return motion->shield->configuration.x_axis.step_gpio_number;
        case KCT_CNC_AXIS_Y:
            return motion->shield->configuration.y_axis.step_gpio_number;
        case KCT_CNC_AXIS_Z:
            return motion->shield->configuration.z_axis.step_gpio_number;
        case KCT_CNC_AXIS_A:
            return motion->shield->configuration.a_axis.step_gpio_number;
        default:
            return GPIO_NUM_NC;
    }
}

esp_err_t kct_cnc_motion_run_hardware_steps(kct_cnc_motion *motion,
    kct_cnc_axis axis, size_t steps, uint32_t period_microseconds)
{
    if(motion == NULL || motion->shield == NULL ||
        steps == 0u || steps > 10000u || period_microseconds > 32767u ||
        axis < KCT_CNC_AXIS_X || axis > KCT_CNC_AXIS_A) {
        return ESP_ERR_INVALID_ARG;
    }
    uint32_t high = motion->shield->configuration.step_pulse_high_microseconds;
    if(high == 0u || high >= period_microseconds || high > 32767u) {
        return ESP_ERR_INVALID_ARG;
    }
    esp_err_t result = kct_cnc_motion_check_step(motion, axis);
    if(result != ESP_OK) {
        return result;
    }

    gpio_num_t pin = kct_cnc_rmt_step_pin(motion, axis);
    if(pin < 0) {
        return ESP_ERR_INVALID_ARG;
    }

    rmt_channel_handle_t channel = NULL;
    rmt_encoder_handle_t encoder = NULL;
    bool enabled = false;
    rmt_tx_channel_config_t channel_config = {
        .gpio_num = pin,
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = 1000000u,
        .mem_block_symbols = 64u,
        .trans_queue_depth = 1u
    };

    result = rmt_new_tx_channel(&channel_config, &channel);
    if(result != ESP_OK) {
        goto cleanup;
    }

    // ESP-IDF 6.1 has no settings for the copy encoder.
    // Empty braces are needed because the configuration has no members.
    rmt_copy_encoder_config_t encoder_config = {};
    result = rmt_new_copy_encoder(&encoder_config, &encoder);
    if(result != ESP_OK) {
        goto cleanup;
    }

    result = rmt_enable(channel);
    if(result != ESP_OK) {
        goto cleanup;
    }

    enabled = true;
    const rmt_symbol_word_t pulse = {
        .level0 = 1u,
        .duration0 = high,
        .level1 = 0u,
        .duration1 = period_microseconds - high
    };

    const rmt_transmit_config_t transmit_config = {.loop_count = 0};
    for(size_t index = 0u; index < steps; index++) {
        // One pulse at a time: always check the active end stop first.
        result = kct_cnc_motion_check_step(motion, axis);
        if(result != ESP_OK) {
            break;
        }
        result = rmt_transmit(channel, encoder, &pulse, sizeof(pulse),
            &transmit_config);
        if(result != ESP_OK) {
            break;
        }
        result = rmt_tx_wait_all_done(channel, 1000);
        if(result != ESP_OK) {
            break;
        }
    }

cleanup:
    if(enabled) {
        esp_err_t closing = rmt_disable(channel);
        if(result == ESP_OK) {
            result = closing;
        }
    }

    if(encoder != NULL) {
        esp_err_t closing = rmt_del_encoder(encoder);
        if(result == ESP_OK) {
            result = closing;
        }
    }

    if(channel != NULL) {
        esp_err_t closing = rmt_del_channel(channel);
        if(result == ESP_OK) {
            result = closing;
        }
    }

    // Return STEP to a low level so the older GPIO API is still usable.
    if(gpio_set_direction(pin, GPIO_MODE_OUTPUT) != ESP_OK ||
        gpio_set_level(pin, 0) != ESP_OK) {
        result = ESP_FAIL;
    }

    if(result != ESP_OK) {
        kct_cnc_motion_emergency_stop(motion);
    }

    return result;
}

// End of file.
