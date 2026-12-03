///
/// @file test_application_audio_wav.c
///
/// @brief Check the actual bundled audio clip and robust PCM streaming.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio_wav.h"
#include "kct_task_configuration.h"

// The stub records what was sent to I2S. It can mimic a short successful
// write, a timeout, or a badly aligned DMA transfer for negative testing.
static size_t total_written;
static size_t call_count;
static bool partial_writes;
static bool stalled_write;
static bool unaligned_write;
static bool failed_write;
static const uint8_t *expected_pcm;

/// @brief Observe the new PCM queue without exposing its implementation.
size_t kct_audio_mock_peak_queue_depth(void);
void kct_audio_mock_fail_next_queue_create(void);
void kct_audio_mock_fail_next_task_create(void);
int kct_rtos_mock_last_task_core(void);

/// @brief Simulate the public audio interface without an ESP32 connected.
esp_err_t kct_audio_controllers_write(kct_audio_controllers *controller,
    const uint8_t *pcm, size_t count, size_t *written,
    uint32_t timeout_milliseconds)
{
    assert(controller != NULL);
    assert(pcm != NULL);
    assert(written != NULL);
    assert(timeout_milliseconds == 1000u);
    assert(count > 0u && count <= 4096u && count % 4u == 0u);
    assert(memcmp(pcm, expected_pcm + total_written, count) == 0);
    call_count++;
    if(failed_write) {
        *written = 0u;
        return ESP_FAIL;
    }
    if(stalled_write) {
        *written = 0u;
        return ESP_OK;
    }
    if(unaligned_write) {
        *written = 1u;
        return ESP_OK;
    }
    *written = partial_writes && count > 4u ? count / 8u * 4u : count;
    total_written += *written;
    return ESP_OK;
}

/// @brief Load the actual release fixture rather than a copied C byte array.
static uint8_t *load_file(const char *path, size_t *length)
{
    FILE *file = fopen(path, "rb");
    assert(file != NULL);
    assert(fseek(file, 0, SEEK_END) == 0);
    const long count = ftell(file);
    assert(count > 44);
    assert(fseek(file, 0, SEEK_SET) == 0);
    uint8_t *result = malloc((size_t)count);
    assert(result != NULL);
    assert(fread(result, 1u, (size_t)count, file) == (size_t)count);
    assert(fclose(file) == 0);
    *length = (size_t)count;
    return result;
}

/// @brief Reset the simulated DMA channel ahead of each scenario.
static void reset_writes(const uint8_t *pcm)
{
    total_written = 0u;
    call_count = 0u;
    partial_writes = false;
    stalled_write = false;
    unaligned_write = false;
    failed_write = false;
    expected_pcm = pcm;
}

/// @brief Reuse the WAV file to exercise format and streaming failures.
int main(int argc, char **argv)
{
    assert(argc == 2);
    size_t length = 0u;
    uint8_t *file = load_file(argv[1], &length);
    // The supplied file has a canonical 44-byte header and stereo samples.
    assert(memcmp(file, "RIFF", 4u) == 0);
    assert(memcmp(file + 8u, "WAVE", 4u) == 0);
    assert(memcmp(file + 36u, "data", 4u) == 0);
    assert((length - 44u) % 4u == 0u);
    kct_audio_controllers audio = {0};
    audio.initialized = true;
    audio.configuration.output_enabled = true;
    audio.configuration.bits_per_sample = 16u;
    audio.configuration.channels = 2u;
    audio.configuration.sample_rate_hertz = 44100u;

    reset_writes(file + 44u);
    assert(kct_audio_test_play_wav(&audio, file, length) == ESP_OK);
    assert(total_written == length - 44u);
    assert(call_count > 1u);
    // The writer must not start until four 4096-byte blocks are prefetched.
    assert(kct_audio_mock_peak_queue_depth() == 4u);
    assert(kct_rtos_mock_last_task_core() ==
        kct_task_configuration_resolve_core(KCT_AUDIO_WRITER_TASK_CORE));

    reset_writes(file + 44u);
    partial_writes = true;
    assert(kct_audio_test_play_wav(&audio, file, length) == ESP_OK);
    assert(total_written == length - 44u);
    assert(call_count > 32u);

    // Failed software-buffer allocation must not write a partial clip.
    reset_writes(file + 44u);
    kct_audio_mock_fail_next_queue_create();
    assert(kct_audio_test_play_wav(&audio, file, length) == ESP_ERR_NO_MEM);
    assert(total_written == 0u && call_count == 0u);

    // Likewise, refuse playback when the DMA writer task cannot be started.
    reset_writes(file + 44u);
    kct_audio_mock_fail_next_task_create();
    assert(kct_audio_test_play_wav(&audio, file, length) == ESP_ERR_NO_MEM);
    assert(total_written == 0u && call_count == 0u);

    reset_writes(file + 44u);
    stalled_write = true;
    assert(kct_audio_test_play_wav(&audio, file, length) == ESP_ERR_TIMEOUT);
    assert(call_count == 1u);

    reset_writes(file + 44u);
    failed_write = true;
    assert(kct_audio_test_play_wav(&audio, file, length) == ESP_FAIL);
    assert(call_count == 1u);

    reset_writes(file + 44u);
    unaligned_write = true;
    assert(kct_audio_test_play_wav(&audio, file, length) == ESP_FAIL);
    assert(call_count == 1u);

    reset_writes(file + 44u);
    audio.configuration.channels = 1u;
    assert(kct_audio_test_play_wav(&audio, file, length) ==
        ESP_ERR_NOT_SUPPORTED);
    audio.configuration.channels = 2u;
    audio.configuration.sample_rate_hertz = 48000u;
    assert(kct_audio_test_play_wav(&audio, file, length) ==
        ESP_ERR_NOT_SUPPORTED);
    audio.configuration.sample_rate_hertz = 44100u;
    audio.initialized = false;
    assert(kct_audio_test_play_wav(&audio, file, length) ==
        ESP_ERR_INVALID_STATE);
    audio.initialized = true;
    assert(kct_audio_test_play_wav(&audio, NULL, length) ==
        ESP_ERR_INVALID_ARG);
    assert(kct_audio_test_play_wav(NULL, file, length) ==
        ESP_ERR_INVALID_ARG);
    assert(kct_audio_test_play_wav(&audio, file, 12u) ==
        ESP_ERR_INVALID_RESPONSE);

    // Make a private copy for fault injection, leaving the release WAV intact.
    uint8_t *broken = malloc(length);
    assert(broken != NULL);
    memcpy(broken, file, length);
    broken[0] = 'X';
    assert(kct_audio_test_play_wav(&audio, broken, length) ==
        ESP_ERR_INVALID_RESPONSE);
    memcpy(broken, file, length);
    broken[4] = 0xff;
    broken[5] = 0xff;
    broken[6] = 0xff;
    broken[7] = 0x7f;
    assert(kct_audio_test_play_wav(&audio, broken, length) ==
        ESP_ERR_INVALID_SIZE);
    memcpy(broken, file, length);
    broken[20] = 3u;  // WAV floating-point format is not supported.
    assert(kct_audio_test_play_wav(&audio, broken, length) ==
        ESP_ERR_NOT_SUPPORTED);
    memcpy(broken, file, length);
    broken[40] ^= 1u;  // A fractional stereo frame is invalid.
    assert(kct_audio_test_play_wav(&audio, broken, length) ==
        ESP_ERR_INVALID_SIZE);
    memcpy(broken, file, length);
    broken[39] = 'X';  // Hide the data chunk from the parser.
    assert(kct_audio_test_play_wav(&audio, broken, length) ==
        ESP_ERR_INVALID_RESPONSE);
    free(broken);
    free(file);
    puts("PASS: bundled WAV playback and malformed audio rejection");
    return 0;
}

// End of file.
