///
/// @file kct_audio_controllers_es8311.h
///
/// @brief Managed ES8311 mono codec playback using standard I2S PCM.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once

#include "driver/i2c_master.h"

#include "kct_audio_controllers.h"
#include "kct_io_expanders_tca9554.h"

/// @brief Owns the ES8311 I2C device and I2S playback channel.
/// @details The master I2C bus and TCA9554 object are borrowed. On the
/// Waveshare 4B board, TCA9554 pin 3 supplies speaker amplifier power.
typedef struct {
    kct_audio_controllers audio;
    i2c_master_dev_handle_t codec_device;
    kct_io_expanders_tca9554 *amplifier_expander;
    bool initialized;
    bool amplifier_enabled;
} kct_audio_controllers_es8311;

/// @brief Start ES8311 playback with a borrowed shared I2C bus and expander.
/// @details Supports 48 kHz, 16-bit mono output, MCLK at 256 times sample
/// rate, and ES8311 at 0x18. No ES7210 microphone support is implied. The
/// amplifier remains disabled until I2S and the codec both succeed.
esp_err_t kct_audio_controllers_es8311_initialize(
    kct_audio_controllers_es8311 *codec,
    i2c_master_bus_handle_t bus_handle,
    kct_io_expanders_tca9554 *amplifier_expander,
    const kct_device_configuration_audio_configuration *configuration);

/// @brief Start ES8311 using the selected Waveshare 4B audio profile.
esp_err_t kct_audio_controllers_es8311_initialize_from_build_profile(
    kct_audio_controllers_es8311 *codec,
    i2c_master_bus_handle_t bus_handle,
    kct_io_expanders_tca9554 *amplifier_expander);

/// @brief Set a bounded DAC output volume, 0 (silent) to 100.
esp_err_t kct_audio_controllers_es8311_set_volume(
    kct_audio_controllers_es8311 *codec, uint8_t percentage);

/// @brief Transfer signed 16-bit mono PCM using the standard audio API.
esp_err_t kct_audio_controllers_es8311_write(
    kct_audio_controllers_es8311 *codec, const uint8_t *pcm_bytes,
    size_t size_bytes, size_t *bytes_written, uint32_t timeout_milliseconds);

/// @brief Disable the speaker first, then release codec and I2S resources.
esp_err_t kct_audio_controllers_es8311_deinitialize(
    kct_audio_controllers_es8311 *codec);

// End of file.
