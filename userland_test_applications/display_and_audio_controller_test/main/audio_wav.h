///
/// @file audio_wav.h
///
/// @brief Play an embedded uncompressed PCM WAV through the KCT I2S driver.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once

#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"
#include "kct_audio_controllers.h"

/// @brief Validate the WAV header and stream its PCM data to I2S.
/// @details PCM must use the rate, sample width and channel count specified
/// by the active YAML audio profile. The buffer must remain valid throughout
/// the call. No dynamic allocation, resampling or compression is involved.
/// Partial I2S writes are retried, but a stalled write is treated as an error.
/// @param audio An already initialised controller with audio output enabled.
/// @param wav File contents, including the RIFF/WAV header.
/// @param length Exact number of bytes in the embedded file.
/// @return ESP_OK when playback is queued or a descriptive ESP-IDF error.
esp_err_t kct_audio_test_play_wav(kct_audio_controllers *audio,
    const uint8_t *wav, size_t length);

// End of file.
