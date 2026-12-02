///
/// @file kct_audio_controllers_es8311.c
///
/// @brief ES8311 clock, playback, volume, and amplifier lifecycle.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "kct_audio_controllers_es8311.h"
#include "kct_device_configuration.h"

/// @brief Transmit one ES8311 register and its eight-bit value.
static esp_err_t kct_audio_controllers_es8311_write_register(
    kct_audio_controllers_es8311 *codec, uint8_t register_number,
    uint8_t value)
{
    const uint8_t message[] = {register_number, value};
    return i2c_master_transmit(codec->codec_device, message,
        sizeof(message), 1000);
}

/// @brief Apply the 48 kHz/12.288 MHz MCLK, 16-bit Philips I2S setup.
/// @details Clock and power settings follow the ES8311 reference driver.
/// The DAC starts at zero volume; the caller explicitly selects a level.
static esp_err_t kct_audio_controllers_es8311_start_codec(
    kct_audio_controllers_es8311 *codec)
{
    // Hardware reset followed by the ES8311 software power-on command.
    const uint8_t startup[][2] = {
        {0x00u, 0x1Fu}, {0x00u, 0x00u}, {0x00u, 0x80u},
        {0x01u, 0x3Fu}, {0x02u, 0x00u}, {0x03u, 0x10u},
        {0x04u, 0x10u}, {0x05u, 0x00u}, {0x06u, 0x03u},
        {0x07u, 0x00u}, {0x08u, 0xFFu}, {0x09u, 0x0Cu},
        {0x0Au, 0x0Cu}, {0x0Du, 0x01u}, {0x0Eu, 0x02u},
        {0x12u, 0x00u}, {0x13u, 0x10u}, {0x1Cu, 0x6Au},
        {0x37u, 0x08u}, {0x32u, 0x00u}
    };

    for(size_t index = 0u; index < sizeof(startup) / sizeof(startup[0]);
        index++) {
        const esp_err_t result = kct_audio_controllers_es8311_write_register(
            codec, startup[index][0], startup[index][1]);
        if(result != ESP_OK) {
            return result;
        }

        if(index == 0u) {
            vTaskDelay(pdMS_TO_TICKS(20u));
        }
    }

    return ESP_OK;
}

/// @brief Start I2S and program the codec with the amplifier held off.
esp_err_t kct_audio_controllers_es8311_initialize(
    kct_audio_controllers_es8311 *codec,
    i2c_master_bus_handle_t bus_handle,
    kct_io_expanders_tca9554 *amplifier_expander,
    const kct_device_configuration_audio_configuration *configuration)
{
    if(codec == NULL || bus_handle == NULL || amplifier_expander == NULL ||
        !amplifier_expander->initialized || configuration == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if(codec->initialized || codec->codec_device != NULL ||
        codec->audio.initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    // Reject formats unsupported by this explicitly clocked codec path.
    if(!configuration->output_enabled || configuration->input_enabled ||
        configuration->sample_rate_hertz != 48000u ||
        configuration->bits_per_sample != 16u ||
        configuration->channels != 1u ||
        configuration->codec_name == NULL ||
        strcmp(configuration->codec_name, "ES8311") != 0 ||
        configuration->master_clock_gpio_number < 0 ||
        configuration->amplifier_enable_gpio_number >= 0) {
        return ESP_ERR_NOT_SUPPORTED;
    }

    codec->amplifier_expander = amplifier_expander;
    esp_err_t result = kct_io_expanders_tca9554_set_level(
        amplifier_expander, 3u, false);
    if(result != ESP_OK) {
        codec->amplifier_expander = NULL;
        return result;
    }

    result = kct_io_expanders_tca9554_set_output(amplifier_expander, 3u);
    if(result != ESP_OK) {
        codec->amplifier_expander = NULL;
        return result;
    }

    const i2c_device_config_t codec_configuration = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = 0x18u,
        .scl_speed_hz = 100000u
    };
    result = i2c_master_bus_add_device(bus_handle, &codec_configuration,
        &codec->codec_device);
    if(result != ESP_OK) {
        codec->amplifier_expander = NULL;
        return result;
    }

    result = kct_audio_controllers_initialize(&codec->audio, configuration);
    if(result == ESP_OK) {
        result = kct_audio_controllers_es8311_start_codec(codec);
    }

    if(result == ESP_OK) {
        // A deliberately low default avoids unexpected full-volume output.
        result = kct_audio_controllers_es8311_write_register(codec,
            0x32u, 0x40u);
    }

    if(result == ESP_OK) {
        result = kct_io_expanders_tca9554_set_level(
            amplifier_expander, 3u, true);
        if(result == ESP_OK) {
            codec->amplifier_enabled = true;
            codec->initialized = true;
            return ESP_OK;
        }
    }

    // Failure must not leave the speaker enabled or stale I2S channels.
    const esp_err_t cleanup_result =
        kct_audio_controllers_es8311_deinitialize(codec);

    return cleanup_result == ESP_OK ? result : cleanup_result;
}

/// @brief Initialise only when the selected profile explicitly names ES8311.
esp_err_t kct_audio_controllers_es8311_initialize_from_build_profile(
    kct_audio_controllers_es8311 *codec,
    i2c_master_bus_handle_t bus_handle,
    kct_io_expanders_tca9554 *amplifier_expander)
{
    const kct_device_configuration_active_profiles *profiles =
        kct_device_configuration_get_profiles();
    if(profiles == NULL || profiles->display == NULL ||
        profiles->display->audio.codec_name == NULL ||
        strcmp(profiles->display->audio.codec_name, "ES8311") != 0) {
        return ESP_ERR_NOT_SUPPORTED;
    }

    const kct_device_configuration_validation_status status =
        kct_device_configuration_check_active_peripherals(
            profiles, false, false, true, NULL);
    if(status != KCT_DEVICE_CONFIGURATION_VALID) {
        return ESP_ERR_INVALID_ARG;
    }

    return kct_audio_controllers_es8311_initialize(codec, bus_handle,
        amplifier_expander, &profiles->display->audio);
}

/// @brief Limit the public gain setting and program the DAC volume register.
esp_err_t kct_audio_controllers_es8311_set_volume(
    kct_audio_controllers_es8311 *codec, uint8_t percentage)
{
    if(codec == NULL || percentage > 100u) {
        return ESP_ERR_INVALID_ARG;
    }
    if(!codec->initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    const uint8_t register_volume = (uint8_t)(percentage * 255u / 100u);
    return kct_audio_controllers_es8311_write_register(codec,
        0x32u, register_volume);
}

/// @brief Forward PCM samples without copying or retaining caller storage.
esp_err_t kct_audio_controllers_es8311_write(
    kct_audio_controllers_es8311 *codec, const uint8_t *pcm_bytes,
    size_t size_bytes, size_t *bytes_written, uint32_t timeout_milliseconds)
{
    if(codec == NULL || !codec->initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    return kct_audio_controllers_write(&codec->audio, pcm_bytes,
        size_bytes, bytes_written, timeout_milliseconds);
}

/// @brief Mute and remove the I2C device before releasing the I2S channels.
esp_err_t kct_audio_controllers_es8311_deinitialize(
    kct_audio_controllers_es8311 *codec)
{
    if(codec == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    codec->initialized = false;
    esp_err_t first_error = ESP_OK;
    if(codec->amplifier_expander != NULL) {
        first_error = kct_io_expanders_tca9554_set_level(
            codec->amplifier_expander, 3u, false);
        if(first_error == ESP_OK) {
            codec->amplifier_enabled = false;
        }
    }

    if(codec->codec_device != NULL) {
        const esp_err_t mute_result =
            kct_audio_controllers_es8311_write_register(codec, 0x32u, 0u);
        if(first_error == ESP_OK) {
            first_error = mute_result;
        }
    }

    const esp_err_t audio_result =
        kct_audio_controllers_deinitialize(&codec->audio);
    if(first_error == ESP_OK) {
        first_error = audio_result;
    }

    if(codec->codec_device != NULL) {
        const esp_err_t device_result =
            i2c_master_bus_rm_device(codec->codec_device);
        if(device_result == ESP_OK) {
            codec->codec_device = NULL;
        }
        if(first_error == ESP_OK) {
            first_error = device_result;
        }
    }

    if(!codec->amplifier_enabled && codec->codec_device == NULL) {
        codec->amplifier_expander = NULL;
    }

    return first_error;
}

// End of file.
