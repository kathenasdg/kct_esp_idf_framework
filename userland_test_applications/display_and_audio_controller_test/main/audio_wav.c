///
/// @file audio_wav.c
///
/// @brief Minimal, bounds-checked RIFF/WAV PCM playback for the audio demo.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "audio_wav.h"
#include "audio_pcm_buffer.h"

/// @brief Read little-endian WAV fields without assuming pointer alignment.
static uint16_t read_u16(const uint8_t *data)
{
    return (uint16_t)((uint16_t)data[0] | (uint16_t)data[1] << 8u);
}

/// @brief Read a 32-bit WAV field, including RIFF chunk lengths.
static uint32_t read_u32(const uint8_t *data)
{
    return (uint32_t)data[0] | (uint32_t)data[1] << 8u |
        (uint32_t)data[2] << 16u | (uint32_t)data[3] << 24u;
}

/// @brief Parse and play only simple, uncompressed integer PCM WAV files.
esp_err_t kct_audio_test_play_wav(kct_audio_controllers *audio,
    const uint8_t *wav, size_t length)
{
    if(audio == NULL || wav == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if(!audio->initialized || !audio->configuration.output_enabled) {
        return ESP_ERR_INVALID_STATE;
    }
    if(length < 44u || memcmp(wav, "RIFF", 4u) != 0 ||
        memcmp(wav + 8u, "WAVE", 4u) != 0) {
        return ESP_ERR_INVALID_RESPONSE;
    }

    // RIFF lengths exclude the first eight bytes. Never follow a chunk past
    // the embedded file, even if its size field is malformed.
    const uint32_t riff_size = read_u32(wav + 4u);
    if(riff_size < 36u || (size_t)riff_size > length - 8u) {
        return ESP_ERR_INVALID_SIZE;
    }
    const size_t riff_end = (size_t)riff_size + 8u;
    bool found_format = false;
    bool found_data = false;
    uint16_t format = 0u;
    uint16_t channels = 0u;
    uint16_t bits = 0u;
    uint16_t frame_size = 0u;
    uint32_t sample_rate = 0u;
    uint32_t bytes_per_second = 0u;
    const uint8_t *pcm = NULL;
    size_t pcm_size = 0u;

    // WAV chunks can appear in different orders and have padding bytes when
    // their payload has an odd length. Find the two chunks we need rather
    // than assuming the audio always starts at byte 44.
    size_t offset = 12u;
    while(offset <= riff_end && riff_end - offset >= 8u) {
        const uint8_t *chunk = wav + offset;
        const size_t chunk_size = read_u32(chunk + 4u);
        offset += 8u;
        if(chunk_size > riff_end - offset) {
            return ESP_ERR_INVALID_SIZE;
        }
        if(memcmp(chunk, "fmt ", 4u) == 0 && !found_format) {
            if(chunk_size < 16u) {
                return ESP_ERR_INVALID_RESPONSE;
            }
            format = read_u16(wav + offset);
            channels = read_u16(wav + offset + 2u);
            sample_rate = read_u32(wav + offset + 4u);
            bytes_per_second = read_u32(wav + offset + 8u);
            frame_size = read_u16(wav + offset + 12u);
            bits = read_u16(wav + offset + 14u);
            found_format = true;
        } else if(memcmp(chunk, "data", 4u) == 0 && !found_data) {
            pcm = wav + offset;
            pcm_size = chunk_size;
            found_data = true;
        }
        offset += chunk_size;
        if((chunk_size & 1u) != 0u) {
            if(offset == riff_end) {
                return ESP_ERR_INVALID_SIZE;
            }
            offset++;
        }
    }
    if(!found_format || !found_data) {
        return ESP_ERR_INVALID_RESPONSE;
    }
    if(format != 1u) {
        // Compressed or floating-point audio needs a separate decoder.
        return ESP_ERR_NOT_SUPPORTED;
    }

    // Standard I2S consumes complete signed PCM frames. A mismatch could
    // change playback speed, distort channels or send partial DMA frames.
    const kct_device_configuration_audio_configuration *profile =
        &audio->configuration;
    if(sample_rate != profile->sample_rate_hertz ||
        channels != profile->channels || bits != profile->bits_per_sample) {
        return ESP_ERR_NOT_SUPPORTED;
    }
    const size_t expected_frame = (size_t)channels * (bits / 8u);
    if(frame_size == 0u || frame_size != expected_frame ||
        (uint64_t)sample_rate * frame_size != bytes_per_second ||
        pcm_size == 0u || pcm_size % frame_size != 0u) {
        return ESP_ERR_INVALID_SIZE;
    }

    // Preload a bounded queue while another task feeds I2S. This also
    // gives raw WAV the same buffering protection as MP3 and Ogg playback.
    kct_audio_test_pcm_output buffered = {0};
    esp_err_t result = kct_audio_test_pcm_begin(&buffered, audio);
    if(result != ESP_OK) {
        return result;
    }
    const size_t max_chunk = 4096u - 4096u % frame_size;
    size_t offset_pcm = 0u;
    while(offset_pcm < pcm_size) {
        size_t count = pcm_size - offset_pcm;
        if(count > max_chunk) {
            count = max_chunk;
        }
        result = kct_audio_test_pcm_write(&buffered,
            pcm + offset_pcm, count);
        if(result != ESP_OK) {
            break;
        }
        offset_pcm += count;
    }
    return kct_audio_test_pcm_finish(&buffered, result);
}

// End of file.
