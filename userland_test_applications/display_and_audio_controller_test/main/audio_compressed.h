///
/// @file audio_compressed.h
///
/// @brief Decode MP3 or Ogg Vorbis into the display board's I2S output.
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

/// @brief Compressed formats understood by this example's audio decoder.
typedef enum {
    KCT_AUDIO_TEST_FORMAT_MP3,
    KCT_AUDIO_TEST_FORMAT_OGG
} kct_audio_test_format;

/// @brief Play a complete MP3 or Ogg Vorbis file stored in memory or flash.
/// @details Decode into small PCM buffers rather than expanding the whole
/// recording. The board's I2S settings must match the decoded 16-bit PCM
/// rate and channel count. No resampling or channel conversion is performed.
/// @param audio Initialised I2S output controller.
/// @param encoded The entire compressed file, held valid until return.
/// @param length Number of encoded bytes.
/// @param format Container/codec to decode.
/// @return ESP_OK after successful transfer, or an error on bad data, audio
/// format mismatch, allocation failure or an unsuccessful I2S write.
esp_err_t kct_audio_test_play_compressed(kct_audio_controllers *audio,
    const uint8_t *encoded, size_t length, kct_audio_test_format format);

/// @brief Play MP3 or Ogg Vorbis from an already mounted file system.
/// @details The caller must mount an SD card, USB drive or other VFS first.
/// This routine opens the file for reading and closes it before returning;
/// no additional audio data is retained after the call.
/// @param audio Initialised I2S output controller.
/// @param path Absolute or relative path to an existing compressed file.
/// @param format MP3 or Ogg Vorbis, as determined by the application.
esp_err_t kct_audio_test_play_compressed_file(kct_audio_controllers *audio,
    const char *path, kct_audio_test_format format);

// End of file.
