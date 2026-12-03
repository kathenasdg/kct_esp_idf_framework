///
/// @file test_cnc_rmt_multi.c
///
/// @brief Verify synchronized stepping and fail-closed cleanup.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <assert.h>
#include <stdlib.h>

#include "driver/rmt_tx.h"
#include "esp_heap_caps.h"
#include "soc/soc_caps.h"
#include "kct_cnc_motion.h"

struct kct_host_rmt_channel { size_t index; bool enabled; bool pending; };
struct kct_host_rmt_encoder { size_t index; bool allocated; };
struct kct_host_rmt_sync { size_t count; };
static struct kct_host_rmt_channel channels[4];
static struct kct_host_rmt_encoder encoders[4];
static struct kct_host_rmt_sync sync_manager;
static size_t channel_count, encoder_count, submissions, completed, resets, group_size;
static size_t axis_steps[4], checks, fail_submission, fail_check, fail_wait;
static size_t outstanding, allocations;
static bool motors_enabled, unsupported, fail_disable;
static uint32_t periods[16];
static uint8_t *retained;

uint8_t *heap_caps_malloc(size_t bytes, unsigned caps)
{
    assert(caps == (MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    allocations++;
    retained = malloc(bytes);
    return retained;
}

void heap_caps_free(uint8_t *pointer)
{
    assert(pointer == retained && allocations == 1u && outstanding == 0u);
    allocations--;
    free(pointer);
    retained = NULL;
}

esp_err_t kct_cnc_motion_check_step(kct_cnc_motion *motion, kct_cnc_axis axis)
{
    assert(motion->armed && axis <= KCT_CNC_AXIS_A && outstanding == 0u);
    checks++;
    return checks == fail_check ? ESP_ERR_INVALID_STATE : ESP_OK;
}

esp_err_t kct_cnc_motion_emergency_stop(kct_cnc_motion *motion)
{
    motion->fault_latched = true;
    motion->armed = false;
    motors_enabled = false;
    return ESP_OK;
}

esp_err_t rmt_new_tx_channel(const rmt_tx_channel_config_t *configuration,
    rmt_channel_handle_t *handle)
{
    assert(configuration->mem_block_symbols == SOC_RMT_MEM_WORDS_PER_CHANNEL);
    assert(configuration->resolution_hz == 1000000u && configuration->trans_queue_depth == 1u);
    assert(channel_count < 4u);
    channels[channel_count] = (struct kct_host_rmt_channel){.index = channel_count};
    *handle = &channels[channel_count++];
    return ESP_OK;
}

esp_err_t rmt_new_copy_encoder(const rmt_copy_encoder_config_t *configuration,
    rmt_encoder_handle_t *handle)
{
    assert(configuration != NULL && encoder_count < 4u);
    encoders[encoder_count] = (struct kct_host_rmt_encoder){encoder_count, true};
    *handle = &encoders[encoder_count++];
    return ESP_OK;
}

esp_err_t rmt_enable(rmt_channel_handle_t channel)
{
    channel->enabled = true;
    return ESP_OK;
}

esp_err_t rmt_new_sync_manager(const rmt_sync_manager_config_t *configuration,
    rmt_sync_manager_handle_t *manager)
{
    if(unsupported) return ESP_ERR_NOT_SUPPORTED;
    group_size = configuration->array_size;
    assert(group_size == channel_count && group_size >= 2u);
    for(size_t index = 0u; index < group_size; index++) {
        assert(configuration->tx_channel_array[index] == &channels[index]);
        assert(channels[index].enabled);
    }
    sync_manager.count = group_size;
    *manager = &sync_manager;
    return ESP_OK;
}

esp_err_t rmt_sync_reset(rmt_sync_manager_handle_t manager)
{
    assert(manager == &sync_manager && outstanding == 0u);
    resets++;
    return ESP_OK;
}

esp_err_t rmt_transmit(rmt_channel_handle_t channel, rmt_encoder_handle_t encoder,
    const rmt_symbol_word_t *symbol, size_t size, const rmt_transmit_config_t *configuration)
{
    assert(channel->enabled && !channel->pending && encoder->allocated);
    assert(channel->index == encoder->index && size == sizeof(*symbol));
    assert(configuration->loop_count == 0 && configuration->flags.queue_nonblocking == 1u);
    assert(symbol->duration0 == 3u && symbol->level1 == 0u && symbol->duration1 > 0u);
    submissions++;
    if(submissions == fail_submission) return ESP_FAIL;
    if(channel->index == 0u) periods[completed / group_size] =
        symbol->duration0 + symbol->duration1;
    else assert(periods[completed / group_size] == symbol->duration0 + symbol->duration1);
    axis_steps[channel->index] += symbol->level0;
    channel->pending = true;
    outstanding++;
    return ESP_OK;
}

esp_err_t rmt_tx_wait_all_done(rmt_channel_handle_t channel, int timeout)
{
    assert(timeout > 0 && submissions % group_size == 0u && channel->pending);
    if(completed + 1u == fail_wait) return ESP_ERR_TIMEOUT;
    completed++;
    channel->pending = false;
    outstanding--;
    return ESP_OK;
}

esp_err_t rmt_disable(rmt_channel_handle_t channel)
{
    assert(channel->enabled);
    if(fail_submission || fail_check || fail_wait || unsupported || fail_disable) {
        assert(!motors_enabled);
    }
    if(fail_disable) return ESP_FAIL;
    channel->enabled = false;
    if(channel->pending) {
        outstanding--;
        channel->pending = false;
    }
    return ESP_OK;
}

esp_err_t rmt_del_sync_manager(rmt_sync_manager_handle_t manager)
{
    assert(manager == &sync_manager && outstanding == 0u);
    for(size_t index = 0u; index < manager->count; index++) assert(!channels[index].enabled);
    manager->count = 0u;
    return ESP_OK;
}

esp_err_t rmt_del_channel(rmt_channel_handle_t channel)
{
    assert(!channel->enabled && sync_manager.count == 0u);
    return ESP_OK;
}

esp_err_t rmt_del_encoder(rmt_encoder_handle_t encoder)
{
    assert(encoder->allocated);
    encoder->allocated = false;
    return ESP_OK;
}

esp_err_t gpio_set_level(gpio_num_t pin, unsigned int level)
{
    assert(pin >= 17 && pin <= 20 && level == 0u);
    return ESP_OK;
}

esp_err_t gpio_set_direction(gpio_num_t pin, int mode)
{
    assert(pin >= 17 && pin <= 20 && mode == GPIO_MODE_OUTPUT);
    return ESP_OK;
}

static void reset(kct_cnc_motion *motion, kct_cnc_shield *shield)
{
    channel_count = encoder_count = submissions = completed = resets = group_size = 0u;
    checks = fail_submission = fail_check = fail_wait = outstanding = 0u;
    unsupported = fail_disable = false;
    for(size_t index = 0u; index < 4u; index++) axis_steps[index] = 0u;
    *motion = (kct_cnc_motion){.shield = shield, .armed = true,
        .direction_selected = {true, true, true, true},
        .direction_positive = {true, false, true, true}};
    motors_enabled = true;
}

int main(void)
{
    kct_cnc_shield shield = {.configuration = {
        .step_pulse_high_microseconds = 3u,
        .x_axis = {.step_gpio_number = 17, .axis_enabled = true},
        .y_axis = {.step_gpio_number = 18, .axis_enabled = true},
        .z_axis = {.step_gpio_number = 19, .axis_enabled = true},
        .a_axis = {.step_gpio_number = 20, .axis_enabled = true}
    }};
    kct_cnc_motion motion;
    const int32_t steps[4] = {6, -3, 2, 1};
    reset(&motion, &shield);
    assert(kct_cnc_motion_run_hardware_line(&motion, steps, 100u, 50u, 2u) == ESP_OK);
    assert(axis_steps[0] == 6u && axis_steps[1] == 3u);
    assert(axis_steps[2] == 2u && axis_steps[3] == 1u);
    assert(completed == 24u && resets == 5u && checks == 28u && allocations == 0u);
    assert(periods[0] == 100u && periods[1] == 75u && periods[2] == 50u);
    assert(periods[3] == 50u && periods[4] == 75u && periods[5] == 100u);
    reset(&motion, &shield);
    const int32_t invalid[4] = {1, 1, 0, 0};
    assert(kct_cnc_motion_run_hardware_line(&motion, invalid, 100u, 50u, 2u) ==
        ESP_ERR_INVALID_STATE);
    assert(allocations == 0u && submissions == 0u);
    reset(&motion, &shield);
    fail_check = 9u;
    assert(kct_cnc_motion_run_hardware_line(&motion, steps, 100u, 50u, 2u) ==
        ESP_ERR_INVALID_STATE);
    assert(completed == 4u && submissions == 4u && motion.fault_latched && allocations == 0u);
    reset(&motion, &shield);
    fail_submission = 2u;
    assert(kct_cnc_motion_run_hardware_line(&motion, steps, 100u, 50u, 2u) == ESP_FAIL);
    assert(completed == 0u && motion.fault_latched && allocations == 0u);
    reset(&motion, &shield);
    fail_wait = 2u;
    assert(kct_cnc_motion_run_hardware_line(&motion, steps, 100u, 50u, 2u) == ESP_ERR_TIMEOUT);
    assert(completed == 1u && motion.fault_latched && allocations == 0u);
    reset(&motion, &shield);
    unsupported = true;
    assert(kct_cnc_motion_run_hardware_line(&motion, steps, 100u, 50u, 2u) ==
        ESP_ERR_NOT_SUPPORTED);
    assert(submissions == 0u && motion.fault_latched && allocations == 0u);
    reset(&motion, &shield);
    fail_submission = 2u;
    fail_disable = true;
    assert(kct_cnc_motion_run_hardware_line(&motion, steps, 100u, 50u, 2u) == ESP_FAIL);
    assert(!motors_enabled && motion.hardware_cleanup_failed && allocations == 1u);
    // Model a reboot; the production code must not free this still-referenced payload.
    free(retained);
    return 0;
}

// End of file.
