///
/// @file test_audio_controllers.c
///
/// @brief Verify I2S profile validation, ownership, playback and teardown.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "kct_audio_controllers.h"
#include "kct_device_configuration.h"

/// @brief Fixed, zero-allocation channel mocks permit leak assertions.
struct kct_test_i2s_channel {
    int index;
    bool allocated;
    bool initialised;
    bool enabled;
};

static struct kct_test_i2s_channel channels[2];
static i2s_std_config_t configured;
static int create_calls;
static int init_calls;
static int enable_calls;
static int delete_calls;
static int fail_at;
static bool delete_failure_once;
static bool reset_failure_once;
static int gpio_sets;
static int amplifier_level;
static uint32_t timeout_ticks;
static bool partial_transfer;
static bool has_custom_profile;
static kct_device_configuration_profile display_profile;
static kct_device_configuration_mcu_controller_boards_build_configuration
    board_profile;
static kct_device_configuration_active_profiles active_profiles;

/// @brief Copy the official Guition output wiring into each test case.
static kct_device_configuration_audio_configuration audio_defaults(void)
{
    return (kct_device_configuration_audio_configuration){
        .interface_name = "I2S",
        .sample_rate_hertz = 44100u,
        .i2s_port = 0u,
        .bits_per_sample = 16u,
        .channels = 2u,
        .bit_clock_gpio_number = 42,
        .word_select_gpio_number = 2,
        .data_out_gpio_number = 41,
        .data_in_gpio_number = GPIO_NUM_NC,
        .master_clock_gpio_number = GPIO_NUM_NC,
        .amplifier_enable_gpio_number = GPIO_NUM_NC,
        .amplifier_enable_active_level = 1u,
        .output_enabled = true,
        .input_enabled = false
    };
}

/// @brief Reset all failure counters between independent test scenarios.
static void reset_mocks(void)
{
    memset(channels, 0, sizeof(channels));
    create_calls = 0;
    init_calls = 0;
    enable_calls = 0;
    delete_calls = 0;
    gpio_sets = 0;
    amplifier_level = -1;
    timeout_ticks = 0u;
    partial_transfer = false;
    fail_at = 0;
    delete_failure_once = false;
    reset_failure_once = false;
    has_custom_profile = false;
    memset(&display_profile, 0, sizeof(display_profile));
    memset(&board_profile, 0, sizeof(board_profile));
    active_profiles.display = &display_profile;
    active_profiles.mcu_board = &board_profile;
}

/// @brief Check that every allocated I2S channel has been released.
static void assert_no_leaks(void)
{
    assert(!channels[0].allocated);
    assert(!channels[1].allocated);
}

/// @brief Fail one selected lifecycle operation for cleanup regression tests.
static esp_err_t maybe_fail(int step)
{
    return step == fail_at ? ESP_FAIL : ESP_OK;
}

esp_err_t i2s_new_channel(const i2s_chan_config_t *cfg,
    i2s_chan_handle_t *transmit, i2s_chan_handle_t *receive)
{
    assert(cfg->id == 0 || cfg->id == 1);
    assert(cfg->role == I2S_ROLE_MASTER);
    // Preserve a DMA queue long enough for the MP3/Ogg decoder to catch up.
    assert(cfg->dma_frame_num == 480u);
    assert(cfg->dma_desc_num == 12u);
    assert(cfg->auto_clear_after_cb);
    // The largest supported 32-bit stereo frame still fits one descriptor.
    assert(cfg->dma_frame_num * 2u * 4u <= 4092u);
    create_calls++;
    if(maybe_fail(1) != ESP_OK) {
        return ESP_FAIL;
    }
    if(transmit != NULL) {
        channels[0].allocated = true;
        channels[0].index = 0;
        *transmit = &channels[0];
    }
    if(receive != NULL) {
        channels[1].allocated = true;
        channels[1].index = 1;
        *receive = &channels[1];
    }
    return ESP_OK;
}

esp_err_t i2s_channel_init_std_mode(i2s_chan_handle_t channel,
    const i2s_std_config_t *cfg)
{
    assert(channel->allocated);
    assert(cfg != NULL);
    init_calls++;
    if(maybe_fail(1 + init_calls) != ESP_OK) {
        return ESP_FAIL;
    }
    configured = *cfg;
    channel->initialised = true;
    return ESP_OK;
}

esp_err_t i2s_channel_enable(i2s_chan_handle_t channel)
{
    assert(channel->initialised);
    enable_calls++;
    if(maybe_fail(3 + enable_calls) != ESP_OK) {
        return ESP_FAIL;
    }
    channel->enabled = true;
    return ESP_OK;
}

esp_err_t i2s_channel_disable(i2s_chan_handle_t channel)
{
    assert(channel->enabled);
    channel->enabled = false;
    return ESP_OK;
}

esp_err_t i2s_del_channel(i2s_chan_handle_t channel)
{
    assert(channel->allocated);
    assert(!channel->enabled);
    delete_calls++;
    if(delete_failure_once) {
        delete_failure_once = false;
        return ESP_FAIL;
    }
    channel->allocated = false;
    channel->initialised = false;
    return ESP_OK;
}

esp_err_t i2s_channel_write(i2s_chan_handle_t channel,
    const uint8_t *samples, size_t bytes, size_t *written, TickType_t ticks)
{
    assert(channel->enabled);
    assert(channel->index == 0);
    assert(samples != NULL);
    timeout_ticks = ticks;
    *written = partial_transfer ? bytes / 2u : bytes;
    return partial_transfer ? ESP_ERR_TIMEOUT : ESP_OK;
}

esp_err_t i2s_channel_read(i2s_chan_handle_t channel,
    uint8_t *samples, size_t bytes, size_t *read_bytes, TickType_t ticks)
{
    assert(channel->enabled);
    assert(channel->index == 1);
    assert(samples != NULL);
    timeout_ticks = ticks;
    memset(samples, 0x12, bytes);
    *read_bytes = bytes;
    return ESP_OK;
}

esp_err_t gpio_reset_pin(gpio_num_t gpio)
{
    assert(gpio == 10);
    if(reset_failure_once) {
        reset_failure_once = false;
        return ESP_FAIL;
    }
    return ESP_OK;
}

esp_err_t gpio_set_direction(gpio_num_t gpio, int mode)
{
    assert(gpio == 10 && mode == GPIO_MODE_OUTPUT);
    return ESP_OK;
}

esp_err_t gpio_set_level(gpio_num_t gpio, unsigned int level)
{
    assert(gpio == 10 && level < 2u);
    amplifier_level = (int)level;
    gpio_sets++;
    return ESP_OK;
}

/// @brief Mock generated profile access while compiling real validation code.
const kct_device_configuration_active_profiles *
    kct_device_configuration_get_profiles(void)
{
    return has_custom_profile ? &active_profiles : NULL;
}

/// @brief Match the real chip comparison for this isolated mock executable.
bool kct_device_configuration_chip_is_compatible(const char *expected,
    const char *actual)
{
    return expected != NULL && actual != NULL &&
        (strcmp(expected, "any") == 0 || strcmp(expected, actual) == 0);
}

/// @brief Ensure bad or unwired configurations never allocate I2S channels.
static void test_validation(void)
{
    reset_mocks();
    kct_audio_controllers controller = {0};
    kct_device_configuration_audio_configuration audio = audio_defaults();
    assert(kct_audio_controllers_initialize(NULL, &audio) ==
        ESP_ERR_INVALID_ARG);
    assert(kct_audio_controllers_initialize(&controller, NULL) ==
        ESP_ERR_INVALID_ARG);
    assert(kct_audio_controllers_deinitialize(NULL) == ESP_ERR_INVALID_ARG);
    assert(kct_audio_controllers_initialize_from_build_profile(
        &controller) == ESP_ERR_INVALID_ARG);
    assert(kct_device_configuration_validate_audio_profile(NULL, NULL) ==
        KCT_DEVICE_CONFIGURATION_INVALID_ARGUMENT);

    audio.output_enabled = false;
    assert(kct_audio_controllers_initialize(&controller, &audio) ==
        ESP_ERR_NOT_SUPPORTED);
    audio = audio_defaults();
    audio.bit_clock_gpio_number = 41;
    assert(kct_device_configuration_validate_audio_profile(&audio,
        "ESP32-S3") == KCT_DEVICE_CONFIGURATION_CONFLICTING_GPIO);
    assert(kct_audio_controllers_initialize(&controller, &audio) ==
        ESP_ERR_INVALID_ARG);
    audio = audio_defaults();
    audio.data_out_gpio_number = 46;
    assert(kct_device_configuration_validate_audio_profile(&audio,
        "ESP32-S3") == KCT_DEVICE_CONFIGURATION_INVALID_GPIO);
    audio = audio_defaults();
    audio.i2s_port = 2u;
    assert(kct_audio_controllers_initialize(&controller, &audio) ==
        ESP_ERR_NOT_SUPPORTED);
    assert(create_calls == 0);
    assert_no_leaks();
}

/// @brief Check PCM frame alignment, timeouts and output-only restrictions.
static void test_output(void)
{
    reset_mocks();
    kct_audio_controllers controller = {0};
    kct_device_configuration_audio_configuration audio = audio_defaults();
    assert(kct_audio_controllers_initialize(&controller, &audio) == ESP_OK);
    assert(controller.initialized);
    assert(controller.transmit_channel != NULL);
    assert(controller.receive_channel == NULL);
    assert(configured.clk_cfg.sample_rate_hz == 44100u);
    assert(configured.slot_cfg.slot_mode == I2S_SLOT_MODE_STEREO);
    assert(configured.gpio_cfg.bclk == 42);
    assert(configured.gpio_cfg.ws == 2);
    assert(configured.gpio_cfg.dout == 41);
    assert(configured.gpio_cfg.din == -1);
    assert(kct_audio_controllers_initialize(&controller, &audio) ==
        ESP_ERR_INVALID_STATE);
    uint8_t samples[8] = {0};
    size_t transferred = 99u;
    assert(kct_audio_controllers_write(&controller, samples, 7u,
        &transferred, 0u) == ESP_ERR_INVALID_SIZE);
    assert(transferred == 0u);
    assert(kct_audio_controllers_write(&controller, samples, 8u,
        &transferred, UINT32_MAX) == ESP_OK);
    assert(transferred == 8u && timeout_ticks == portMAX_DELAY);
    partial_transfer = true;
    assert(kct_audio_controllers_write(&controller, samples, 8u,
        &transferred, 25u) == ESP_ERR_TIMEOUT);
    assert(transferred == 4u && timeout_ticks == 25u);
    assert(kct_audio_controllers_read(&controller, samples, 8u,
        &transferred, 0u) == ESP_ERR_INVALID_STATE);
    assert(kct_audio_controllers_deinitialize(&controller) == ESP_OK);
    assert(kct_audio_controllers_deinitialize(&controller) == ESP_OK);
    assert_no_leaks();
}

/// @brief Inject failures after resource acquisition and verify restoration.
static void test_failures(void)
{
    for(int failure = 1; failure <= 5; failure++) {
        reset_mocks();
        fail_at = failure;
        kct_audio_controllers controller = {0};
        kct_device_configuration_audio_configuration audio = audio_defaults();
        audio.input_enabled = true;
        audio.data_in_gpio_number = 9;
        assert(kct_audio_controllers_initialize(&controller, &audio) ==
            ESP_FAIL);
        assert(!controller.initialized);
        assert(controller.transmit_channel == NULL);
        assert(controller.receive_channel == NULL);
        assert_no_leaks();
    }
}

/// @brief Check duplex capture, mono formatting and optional enable GPIO.
static void test_duplex_and_amplifier(void)
{
    reset_mocks();
    kct_audio_controllers controller = {0};
    kct_device_configuration_audio_configuration audio = audio_defaults();
    audio.input_enabled = true;
    audio.data_in_gpio_number = 9;
    audio.bits_per_sample = 32u;
    audio.channels = 1u;
    audio.amplifier_enable_gpio_number = 10;
    assert(kct_audio_controllers_initialize(&controller, &audio) == ESP_OK);
    assert(controller.receive_channel != NULL);
    assert(configured.slot_cfg.data_bit_width == I2S_DATA_BIT_WIDTH_32BIT);
    assert(configured.slot_cfg.slot_mode == I2S_SLOT_MODE_MONO);
    assert(amplifier_level == 1);
    uint8_t samples[8] = {0};
    size_t transferred = 0u;
    assert(kct_audio_controllers_read(&controller, samples, 8u,
        &transferred, 15u) == ESP_OK);
    assert(transferred == 8u && samples[0] == 0x12);
    assert(timeout_ticks == 15u);
    assert(kct_audio_controllers_deinitialize(&controller) == ESP_OK);
    assert(amplifier_level == 0);
    assert(gpio_sets >= 3);
    assert_no_leaks();
}

/// @brief A failed I2S delete must not discard the only live handle.
static void test_cleanup_retry(void)
{
    reset_mocks();
    kct_audio_controllers controller = {0};
    kct_device_configuration_audio_configuration audio = audio_defaults();
    audio.amplifier_enable_gpio_number = 10;
    assert(kct_audio_controllers_initialize(&controller, &audio) == ESP_OK);
    delete_failure_once = true;
    reset_failure_once = true;
    assert(kct_audio_controllers_deinitialize(&controller) == ESP_FAIL);
    assert(!controller.initialized);
    assert(controller.transmit_channel != NULL);
    assert(controller.amplifier_gpio_owned);
    // A second attempt can finish releasing both partially owned resources.
    assert(kct_audio_controllers_deinitialize(&controller) == ESP_OK);
    assert(!controller.amplifier_gpio_owned);
    assert(controller.transmit_channel == NULL);
    assert(amplifier_level == 0);
    assert_no_leaks();
}

/// @brief Verify profile-based setup rejects pins needed by active display.
static void test_profile_conflicts(void)
{
    reset_mocks();
    has_custom_profile = true;
    display_profile.audio = audio_defaults();
    display_profile.display_interface = "QSPI";
    display_profile.display_chip_select_gpio_number = 45;
    display_profile.display_clock_gpio_number = 47;
    display_profile.display_data_out_gpio_number = 21;
    display_profile.display_data_in_gpio_number = 48;
    display_profile.display_qspi_data2_gpio_number = 40;
    display_profile.display_qspi_data3_gpio_number = 39;
    display_profile.display_reset_gpio_number = GPIO_NUM_NC;
    display_profile.display_backlight_gpio_number = 1;
    display_profile.touch_runtime_supported = false;
    display_profile.microcontroller_chip = "ESP32-S3";
    display_profile.audio.data_out_gpio_number = 47;
    kct_audio_controllers controller = {0};
    assert(kct_audio_controllers_initialize_from_build_profile(
        &controller) == ESP_ERR_INVALID_ARG);
    assert(create_calls == 0);
    display_profile.audio.data_out_gpio_number = 41;
    assert(kct_audio_controllers_initialize_from_build_profile(
        &controller) == ESP_OK);
    assert(kct_audio_controllers_deinitialize(&controller) == ESP_OK);
    assert_no_leaks();
}

int main(void)
{
    test_validation();
    test_output();
    test_failures();
    test_duplex_and_amplifier();
    test_cleanup_retry();
    test_profile_conflicts();
    return 0;
}

// End of file.
