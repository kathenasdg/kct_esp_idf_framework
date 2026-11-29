///
/// @file ledc.h
///
/// @brief Host LEDC PWM API declarations for motor-driver safety tests.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once
// The LEDC declarations allow PWM safety checks to inspect requested duty and
// direction changes without a real timer.

#include <stdint.h>

#include "esp_err.h"

/// @brief The mock uses integer channel and speed-mode identifiers.
typedef int ledc_channel_t;
typedef int ledc_mode_t;

/// @brief Minimal ESP-IDF LEDC options used by the standalone motor example.
enum {
    LEDC_LOW_SPEED_MODE = 0,
    LEDC_TIMER_10_BIT = 10,
    LEDC_TIMER_0 = 0,
    LEDC_AUTO_CLK = 0,
    LEDC_CHANNEL_0 = 0,
    LEDC_CHANNEL_1 = 1
};

/// @brief PWM timer and channel parameters recorded by motor initialization.
typedef struct { int speed_mode; int timer_num; int duty_resolution; unsigned
    int freq_hz; int clk_cfg; } ledc_timer_config_t;
typedef struct { int gpio_num; int speed_mode; int channel; int timer_sel;
    uint32_t duty; int hpoint; } ledc_channel_config_t;

/// @brief Accept timer/channel setup, and capture requested duty transitions.
/// @details The implementation tracks the pending and committed duty
/// separately,
/// allowing the tests to detect unsafe direction changes at nonzero PWM duty.
esp_err_t ledc_timer_config(const ledc_timer_config_t *cfg);
esp_err_t ledc_channel_config(const ledc_channel_config_t *cfg);
esp_err_t ledc_stop(ledc_mode_t mode, ledc_channel_t channel,
    uint32_t idle_level);
esp_err_t ledc_set_duty(ledc_mode_t mode, ledc_channel_t channel,
    uint32_t duty);
esp_err_t ledc_update_duty(ledc_mode_t mode, ledc_channel_t channel);

// End of file.
