///
/// @file kct_audio_controllers.c
///
/// @brief Lifecycle, raw PCM transfer and GPIO safety for standard I2S.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "freertos/FreeRTOS.h"

#include "driver/gpio.h"
#include "driver/i2s_std.h"
#include "esp_err.h"

#include "kct_audio_controllers.h"
#include "kct_device_configuration.h"

/// @brief Translate a profile validation outcome into a public ESP-IDF error.
static esp_err_t kct_audio_controllers_profile_error(
    kct_device_configuration_validation_status status)
{
    if(status == KCT_DEVICE_CONFIGURATION_VALID) {
        return ESP_OK;
    }

    if(status == KCT_DEVICE_CONFIGURATION_UNSUPPORTED_INTERFACE ||
        status == KCT_DEVICE_CONFIGURATION_UNSUPPORTED_CONTROLLER) {
        return ESP_ERR_NOT_SUPPORTED;
    }

    if(status == KCT_DEVICE_CONFIGURATION_INCOMPLETE) {
        return ESP_ERR_NOT_SUPPORTED;
    }

    return ESP_ERR_INVALID_ARG;
}

/// @brief Record the first error but continue resource teardown.
static void kct_audio_controllers_record_error(esp_err_t result,
    esp_err_t *first_error)
{
    if(result != ESP_OK && *first_error == ESP_OK) {
        *first_error = result;
    }
}

/// @brief Translate user timeouts, preserving an explicit infinite wait.
static TickType_t kct_audio_controllers_wait_ticks(uint32_t timeout_milliseconds)
{
    if(timeout_milliseconds == UINT32_MAX) {
        return portMAX_DELAY;
    }

    return pdMS_TO_TICKS(timeout_milliseconds);
}

/// @brief Disable an amplifier and release its optional dedicated GPIO.
static esp_err_t kct_audio_controllers_release_amplifier(
    kct_audio_controllers *controller)
{
    if(!controller->amplifier_gpio_owned) {
        return ESP_OK;
    }

    const gpio_num_t gpio =
        controller->configuration.amplifier_enable_gpio_number;
    const unsigned int inactive =
        controller->configuration.amplifier_enable_active_level == 0u ?
            1u : 0u;
    esp_err_t first = gpio_set_level(gpio, inactive);
    const esp_err_t reset_result = gpio_reset_pin(gpio);
    kct_audio_controllers_record_error(reset_result, &first);
    if(reset_result == ESP_OK) {
        controller->amplifier_gpio_owned = false;
    }

    return first;
}

/// @brief Release channels even when one enable or initialise step failed.
esp_err_t kct_audio_controllers_deinitialize(
    kct_audio_controllers *controller)
{
    if(controller == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    // Prevent further streaming even if an underlying release call fails.
    controller->initialized = false;
    // Stop the amplifier first so a changing I2S clock cannot cause noise.
    esp_err_t first = kct_audio_controllers_release_amplifier(controller);
    if(controller->receive_channel != NULL) {
        if(controller->receive_enabled) {
            const esp_err_t result =
                i2s_channel_disable(controller->receive_channel);
            kct_audio_controllers_record_error(result, &first);
            if(result == ESP_OK) {
                controller->receive_enabled = false;
            }
        }
        if(!controller->receive_enabled) {
            const esp_err_t result =
                i2s_del_channel(controller->receive_channel);
            kct_audio_controllers_record_error(result, &first);
            if(result == ESP_OK) {
                controller->receive_channel = NULL;
            }
        }
    }

    if(controller->transmit_channel != NULL) {
        if(controller->transmit_enabled) {
            const esp_err_t result =
                i2s_channel_disable(controller->transmit_channel);
            kct_audio_controllers_record_error(result, &first);
            if(result == ESP_OK) {
                controller->transmit_enabled = false;
            }
        }

        if(!controller->transmit_enabled) {
            const esp_err_t result =
                i2s_del_channel(controller->transmit_channel);
            kct_audio_controllers_record_error(result, &first);
            if(result == ESP_OK) {
                controller->transmit_channel = NULL;
            }
        }
    }

    // Keep ownership of any resource which failed to release so a later
    // deinitialise call can retry; never lose a live ESP-IDF channel handle.
    if(controller->transmit_channel == NULL &&
        controller->receive_channel == NULL &&
        !controller->amplifier_gpio_owned) {
        *controller = (kct_audio_controllers){0};
    }
    return first;
}

/// @brief Build one slot configuration for the selected PCM format.
static i2s_std_slot_config_t kct_audio_controllers_slots(
    const kct_device_configuration_audio_configuration *configuration)
{
    const i2s_std_slot_config_t mono16 =
        I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT,
            I2S_SLOT_MODE_MONO);
    const i2s_std_slot_config_t stereo16 =
        I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT,
            I2S_SLOT_MODE_STEREO);
    const i2s_std_slot_config_t mono32 =
        I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT,
            I2S_SLOT_MODE_MONO);
    const i2s_std_slot_config_t stereo32 =
        I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT,
            I2S_SLOT_MODE_STEREO);

    if(configuration->bits_per_sample == 32u) {
        return configuration->channels == 2u ? stereo32 : mono32;
    }

    return configuration->channels == 2u ? stereo16 : mono16;
}

/// @brief Prepare the optional external amplifier in an inactive state.
static esp_err_t kct_audio_controllers_prepare_amplifier(
    kct_audio_controllers *controller)
{
    const gpio_num_t gpio =
        controller->configuration.amplifier_enable_gpio_number;
    if(gpio < 0) {
        return ESP_OK;
    }

    // Track ownership before configuration so a failed direction change can
    // still reset the pin during the single common cleanup path.
    esp_err_t result = gpio_reset_pin(gpio);
    if(result != ESP_OK) {
        return result;
    }

    controller->amplifier_gpio_owned = true;
    result = gpio_set_direction(gpio, GPIO_MODE_OUTPUT);
    if(result != ESP_OK) {
        return result;
    }

    const unsigned int inactive =
        controller->configuration.amplifier_enable_active_level == 0u ?
            1u : 0u;

    return gpio_set_level(gpio, inactive);
}

/// @brief Initialise explicit I2S wiring, acquiring no display resources.
esp_err_t kct_audio_controllers_initialize(
    kct_audio_controllers *controller,
    const kct_device_configuration_audio_configuration *configuration)
{
    if(controller == NULL || configuration == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if(controller->initialized || controller->transmit_channel != NULL ||
        controller->receive_channel != NULL || controller->amplifier_gpio_owned)
        {
        return ESP_ERR_INVALID_STATE;
    }

    // Even manual wiring can use the build profile's chip name to reject
    // output assignments to input-only or unavailable target GPIOs.
    const kct_device_configuration_active_profiles *profiles =
        kct_device_configuration_get_profiles();
    const char *chip = profiles != NULL && profiles->display != NULL ?
        profiles->display->microcontroller_chip : NULL;
    kct_device_configuration_validation_status status =
        kct_device_configuration_validate_audio_profile(configuration, chip);
    if(status != KCT_DEVICE_CONFIGURATION_VALID) {
        return kct_audio_controllers_profile_error(status);
    }

    // ESP-IDF also checks whether this target actually implements the
    // requested I2S port when the channel is allocated below.
    controller->configuration = *configuration;
    esp_err_t result = kct_audio_controllers_prepare_amplifier(controller);
    if(result != ESP_OK) {
        goto fail;
    }

    // Allocate TX and RX together when full duplex is requested. Both share
    // the same peripheral and standard-I2S clock/slot configuration.
    i2s_chan_config_t channel_config = I2S_CHANNEL_DEFAULT_CONFIG(
        configuration->i2s_port, I2S_ROLE_MASTER);

    // At 44.1 kHz, twelve blocks of 480 audio frames provide about 131 ms
    // of DMA capacity. The default, much smaller queue can run dry while
    // MP3/Ogg decoding or display activity temporarily occupies the CPU.
    // Each block is at most 480 * 2 slots * 4 bytes = 3840 bytes, safely
    // below ESP-IDF's 4092-byte DMA descriptor limit even for 32-bit audio.
    // These settings apply to capture too when full duplex is requested.
    channel_config.dma_frame_num = 480u;
    channel_config.dma_desc_num = 12u;

    // If the producer falls behind, send silence instead of repeating old
    // samples from a recycled TX DMA block. A true underrun still needs
    // investigation; this flag only avoids audible stale-buffer repeats.
    channel_config.auto_clear_after_cb = true;
    result = i2s_new_channel(&channel_config,
        configuration->output_enabled ? &controller->transmit_channel : NULL,
        configuration->input_enabled ? &controller->receive_channel : NULL);
    if(result != ESP_OK) {
        goto fail;
    }

    i2s_std_config_t std_config = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(44100),
        .slot_cfg = kct_audio_controllers_slots(configuration),
        .gpio_cfg = {
            .mclk = configuration->master_clock_gpio_number,
            .bclk = configuration->bit_clock_gpio_number,
            .ws = configuration->word_select_gpio_number,
            .dout = configuration->output_enabled ?
                configuration->data_out_gpio_number : I2S_GPIO_UNUSED,
            .din = configuration->input_enabled ?
                configuration->data_in_gpio_number : I2S_GPIO_UNUSED,
            .invert_flags = {
                .mclk_inv = false,
                .bclk_inv = false,
                .ws_inv = false
            }
        }
    };

    std_config.clk_cfg.sample_rate_hz = configuration->sample_rate_hertz;

    if(controller->transmit_channel != NULL) {
        result = i2s_channel_init_std_mode(controller->transmit_channel,
            &std_config);
        if(result != ESP_OK) {
            goto fail;
        }
    }
    if(controller->receive_channel != NULL) {
        result = i2s_channel_init_std_mode(controller->receive_channel,
            &std_config);
        if(result != ESP_OK) {
            goto fail;
        }
    }

    if(controller->transmit_channel != NULL) {
        result = i2s_channel_enable(controller->transmit_channel);
        if(result != ESP_OK) {
            goto fail;
        }
        controller->transmit_enabled = true;
    }

    if(controller->receive_channel != NULL) {
        result = i2s_channel_enable(controller->receive_channel);
        if(result != ESP_OK) {
            goto fail;
        }
        controller->receive_enabled = true;
    }

    // Only enable the amplifier after all I2S clocks are up and running.
    if(controller->amplifier_gpio_owned) {
        result = gpio_set_level(
            configuration->amplifier_enable_gpio_number,
            configuration->amplifier_enable_active_level);
        if(result != ESP_OK) {
            goto fail;
        }
    }

    controller->initialized = true;

    return ESP_OK;

fail:
    // Preserve the reason for failure even if subsequent cleanup also fails.
    (void)kct_audio_controllers_deinitialize(controller);

    return result;
}

/// @brief Validate the selected screen's audio against active display pins.
esp_err_t kct_audio_controllers_initialize_from_build_profile(
    kct_audio_controllers *controller)
{
    if(controller == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    const kct_device_configuration_active_profiles *profiles =
        kct_device_configuration_get_profiles();
    if(profiles == NULL || profiles->display == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    const kct_device_configuration_audio_configuration *audio =
        &profiles->display->audio;
    if(!audio->input_enabled && !audio->output_enabled) {
        return ESP_ERR_NOT_SUPPORTED;
    }

    const kct_device_configuration_validation_status status =
        kct_device_configuration_check_active_peripherals(
            profiles, false, false, true, NULL);
    if(status != KCT_DEVICE_CONFIGURATION_VALID) {
        return kct_audio_controllers_profile_error(status);
    }

    return kct_audio_controllers_initialize(controller, audio);
}

/// @brief Check the PCM frame size before calling the ESP-IDF DMA driver.
static bool kct_audio_controllers_valid_transfer(
    const kct_audio_controllers *controller, size_t size_bytes)
{
    const size_t frame_size =
        (size_t)(controller->configuration.bits_per_sample / 8u) *
        controller->configuration.channels;

    return size_bytes > 0u && frame_size > 0u &&
        size_bytes % frame_size == 0u;
}

/// @brief Transfer caller-owned PCM buffers without retaining a pointer.
esp_err_t kct_audio_controllers_write(
    kct_audio_controllers *controller, const uint8_t *pcm_bytes,
    size_t size_bytes, size_t *bytes_written, uint32_t timeout_milliseconds)
{
    if(bytes_written == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    *bytes_written = 0u;
    if(controller == NULL || pcm_bytes == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if(!controller->initialized || controller->transmit_channel == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    if(!kct_audio_controllers_valid_transfer(controller, size_bytes)) {
        return ESP_ERR_INVALID_SIZE;
    }

    return i2s_channel_write(controller->transmit_channel, pcm_bytes,
        size_bytes, bytes_written,
        kct_audio_controllers_wait_ticks(timeout_milliseconds));
}

/// @brief Read optional microphone samples into a caller-provided buffer.
esp_err_t kct_audio_controllers_read(
    kct_audio_controllers *controller, uint8_t *pcm_bytes,
    size_t size_bytes, size_t *bytes_read, uint32_t timeout_milliseconds)
{
    if(bytes_read == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    *bytes_read = 0u;
    if(controller == NULL || pcm_bytes == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if(!controller->initialized || controller->receive_channel == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    if(!kct_audio_controllers_valid_transfer(controller, size_bytes)) {
        return ESP_ERR_INVALID_SIZE;
    }

    return i2s_channel_read(controller->receive_channel, pcm_bytes,
        size_bytes, bytes_read, kct_audio_controllers_wait_ticks(timeout_milliseconds));
}

// End of file.
