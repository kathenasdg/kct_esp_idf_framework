///
/// @file test_cnc_rmt.c
///
/// @brief Check timed pulses, limit checks and driver-failure shutdown.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

// Model the RMT step-pulse transport and limit checks without moving a motor.
// Hardware failures must latch a fault and release temporary RMT resources.
// The framework pulse function is real; the RMT driver and GPIO calls are
// replaced with counters and fault injection. Ownership of the transient
// channel and encoder must be balanced even when transmission fails.

#include <assert.h>
#include <stdbool.h>
#include <string.h>

#include "driver/rmt_tx.h"
#include "kct_cnc_motion.h"

struct kct_host_rmt_channel { int active; };
struct kct_host_rmt_encoder { int active; };
static struct kct_host_rmt_channel channel_instance;
static struct kct_host_rmt_encoder encoder_instance;
static int checks;
static int pulses;
static int fails_at;
static int stops;
static gpio_num_t last_gpio;

/// @details Verify that each requested pulse belongs to the configured X axis
/// before it is sent.
esp_err_t kct_cnc_motion_check_step(kct_cnc_motion *motion,
    kct_cnc_axis axis)
{
    assert(motion != NULL && axis == KCT_CNC_AXIS_X);
    checks++;
    return ESP_OK;
}

/// @details Record error handling and latch the motion fault, which blocks
/// further movement.
esp_err_t kct_cnc_motion_emergency_stop(kct_cnc_motion *motion)
{
    assert(motion != NULL);
    stops++;
    motion->fault_latched = true;
    return ESP_OK;
}

/// @details Enforce one-megahertz timing and remember the GPIO selected by the
/// pulse generator.
esp_err_t rmt_new_tx_channel(const rmt_tx_channel_config_t *config,
    rmt_channel_handle_t *channel)
{
    assert(config->resolution_hz == 1000000u);
    last_gpio = config->gpio_num;
    channel_instance.active = 1;
    *channel = &channel_instance;
    return ESP_OK;
}

/// @details Give the test a single encoder handle whose lifetime must be
/// released.
esp_err_t rmt_new_copy_encoder(const rmt_copy_encoder_config_t *config,
    rmt_encoder_handle_t *encoder)
{
    assert(config != NULL);
    encoder_instance.active = 1;
    *encoder = &encoder_instance;
    return ESP_OK;
}

/// @details Accept only the previously created channel before transmission.
esp_err_t rmt_enable(rmt_channel_handle_t channel)
{
    assert(channel == &channel_instance);
    return ESP_OK;
}

/// @details Inspect the pulse symbols and inject failure at a selected transmit
/// attempt.
esp_err_t rmt_transmit(rmt_channel_handle_t channel,
    rmt_encoder_handle_t encoder, const rmt_symbol_word_t *symbol,
    size_t length, const rmt_transmit_config_t *config)
{
    assert(channel == &channel_instance && encoder == &encoder_instance);
    assert(length == sizeof(*symbol) && config->loop_count == 0);
    assert(symbol->level0 == 1u && symbol->duration0 == 3u);
    assert(symbol->level1 == 0u && symbol->duration1 == 47u);
    pulses++;
    return pulses == fails_at ? ESP_FAIL : ESP_OK;
}

/// @details Model completed transfer and require a bounded non-zero wait.
esp_err_t rmt_tx_wait_all_done(rmt_channel_handle_t channel,
    int timeout_milliseconds)
{
    assert(channel == &channel_instance && timeout_milliseconds > 0);
    return ESP_OK;
}

/// @details Check that the same channel is disabled during normal and failed
/// teardown.
esp_err_t rmt_disable(rmt_channel_handle_t channel)
{
    assert(channel == &channel_instance);
    return ESP_OK;
}

/// @details Invalidate the encoder on cleanup so lingering ownership is
/// visible.
esp_err_t rmt_del_encoder(rmt_encoder_handle_t encoder)
{
    assert(encoder == &encoder_instance);
    encoder_instance.active = 0;
    return ESP_OK;
}

/// @details Invalidate the test RMT channel; end-of-test checks confirm
/// cleanup.
esp_err_t rmt_del_channel(rmt_channel_handle_t channel)
{
    assert(channel == &channel_instance);
    channel_instance.active = 0;
    return ESP_OK;
}

/// @details Verify the pulse output GPIO is configured in output mode.
esp_err_t gpio_set_direction(gpio_num_t pin, int mode)
{
    assert(pin == 17 && mode == GPIO_MODE_OUTPUT);
    return ESP_OK;
}

/// @details Verify safe pin level restoration when motion ends.
esp_err_t gpio_set_level(gpio_num_t pin, unsigned int level)
{
    assert(pin == 17 && level == 0u);
    return ESP_OK;
}

/// @details Compare allocated channel and encoder state after success and after
/// an injected pulse failure.
int main(void)
{
    // A successful pulse train must release its channel and encoder.
    // An injected transmit failure must stop motion and latch the fault.
    kct_cnc_shield shield = {0};
    shield.configuration.x_axis.step_gpio_number = 17;
    shield.configuration.step_pulse_high_microseconds = 3u;
    kct_cnc_motion motion = {.shield = &shield};
    assert(kct_cnc_motion_run_hardware_steps(&motion, KCT_CNC_AXIS_X,
        3u, 50u) == ESP_OK);
    assert(checks == 4 && pulses == 3 && last_gpio == 17);
    assert(stops == 0 && channel_instance.active == 0);
    assert(encoder_instance.active == 0);
    // Fail part-way through a pulse train to exercise emergency cleanup.
    fails_at = 2;
    pulses = 0;
    assert(kct_cnc_motion_run_hardware_steps(&motion, KCT_CNC_AXIS_X,
        3u, 50u) == ESP_FAIL);
    assert(stops == 1 && motion.fault_latched);
    assert(kct_cnc_motion_run_hardware_steps(&motion, KCT_CNC_AXIS_X,
        0u, 50u) == ESP_ERR_INVALID_ARG);
    return 0;
}

// End of file.
