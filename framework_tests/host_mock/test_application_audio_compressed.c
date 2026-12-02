///
/// @file test_application_audio_compressed.c
///
/// @brief Exercise compressed playback framing, error paths and VFS input.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio_compressed.h"
#include "esp_audio_simple_dec.h"

/// @brief Minimal implementation of a fake decoder, not a real MP3 codec.
struct mock_audio_decoder {
    esp_audio_simple_dec_type_t type;
};

static struct mock_audio_decoder instance;
static bool opened;
static bool output_too_small;
static bool fail_decode;
static bool stall_decode;
static bool invalid_info;
static bool fail_write;
static bool stall_write;
static bool partial_write;
static size_t bytes_sent;
static size_t decode_calls;
static size_t open_count;
static size_t close_count;
static size_t register_count;

/// @brief Pretend both configured audio formats have registered decoders.
esp_audio_err_t esp_audio_dec_register_default(void)
{
    return ESP_AUDIO_ERR_OK;
}

/// @brief Model registry setup as independent of each individual recording.
void esp_audio_dec_unregister_default(void)
{
}

esp_audio_err_t esp_audio_simple_dec_register_default(void)
{
    register_count++;
    return ESP_AUDIO_ERR_OK;
}

esp_audio_err_t esp_audio_simple_check_audio_type(
    esp_audio_simple_dec_type_t type)
{
    return type == ESP_AUDIO_SIMPLE_DEC_TYPE_NONE ? ESP_AUDIO_ERR_FAIL :
        ESP_AUDIO_ERR_OK;
}

/// @brief Check each playback constructs a fresh parser for the file type.
esp_audio_err_t esp_audio_simple_dec_open(esp_audio_simple_dec_cfg_t *cfg,
    esp_audio_simple_dec_handle_t *handle)
{
    assert(cfg != NULL && handle != NULL && !opened);
    assert(!cfg->use_frame_dec);
    instance.type = cfg->dec_type;
    *handle = &instance;
    opened = true;
    open_count++;
    return ESP_AUDIO_ERR_OK;
}

/// @brief Consume compressed bytes while generating synthetic PCM frames.
/// @details Deliberately test the decoder's larger-buffer retry contract.
esp_audio_err_t esp_audio_simple_dec_process(
    esp_audio_simple_dec_handle_t handle, esp_audio_simple_dec_raw_t *raw,
    esp_audio_simple_dec_out_t *frame)
{
    assert(handle == &instance && opened);
    assert(raw != NULL && frame != NULL);
    decode_calls++;
    if(fail_decode) {
        return ESP_AUDIO_ERR_FAIL;
    }
    if(output_too_small) {
        output_too_small = false;
        frame->needed_size = 16384u;
        return ESP_AUDIO_ERR_BUFF_NOT_ENOUGH;
    }
    if(stall_decode) {
        return ESP_AUDIO_ERR_OK;
    }
    raw->consumed = raw->len;
    if(raw->len > 0u) {
        // The real decoder reports PCM frames, not a copy of the compressed
        // bytes. Use known complete stereo frames for the fake I2S stream.
        frame->decoded_size = 1024u;
        memset(frame->buffer, 0x2au, 1024u);
    }
    return ESP_AUDIO_ERR_OK;
}

/// @brief Supply one fixed 44.1 kHz stereo 16-bit PCM output description.
esp_audio_err_t esp_audio_simple_dec_get_info(
    esp_audio_simple_dec_handle_t handle, esp_audio_simple_dec_info_t *info)
{
    assert(handle == &instance && opened);
    info->sample_rate = invalid_info ? 48000u : 44100u;
    info->bits_per_sample = 16u;
    info->channel = 2u;
    return ESP_AUDIO_ERR_OK;
}

/// @brief Every test scenario must close the decoder even after failure.
void esp_audio_simple_dec_close(esp_audio_simple_dec_handle_t handle)
{
    assert(handle == &instance && opened);
    opened = false;
    close_count++;
}

/// @brief Simulate normal, partial, failed and completely stalled DMA writes.
esp_err_t kct_audio_controllers_write(kct_audio_controllers *audio,
    const uint8_t *pcm, size_t count, size_t *written,
    uint32_t timeout_milliseconds)
{
    assert(audio != NULL && pcm != NULL && written != NULL);
    assert(timeout_milliseconds == 1000u && count > 0u && count % 4u == 0u);
    if(fail_write) {
        *written = 0u;
        return ESP_FAIL;
    }
    if(stall_write) {
        *written = 0u;
        return ESP_OK;
    }
    *written = partial_write && count >= 8u ? count / 2u : count;
    bytes_sent += *written;
    return ESP_OK;
}

/// @brief Restore fake fault conditions without changing registry ownership.
static void reset_case(void)
{
    output_too_small = false;
    fail_decode = false;
    stall_decode = false;
    invalid_info = false;
    fail_write = false;
    stall_write = false;
    partial_write = false;
    bytes_sent = 0u;
    decode_calls = 0u;
}

/// @brief Check real fixture headers as well as the fake decoder stream.
static uint8_t *read_fixture(const char *path, size_t *length)
{
    FILE *file = fopen(path, "rb");
    assert(file != NULL);
    assert(fseek(file, 0, SEEK_END) == 0);
    long size = ftell(file);
    assert(size > 100);
    assert(fseek(file, 0, SEEK_SET) == 0);
    uint8_t *data = malloc((size_t)size);
    assert(data != NULL);
    assert(fread(data, 1u, (size_t)size, file) == (size_t)size);
    assert(fclose(file) == 0);
    *length = (size_t)size;
    return data;
}

int main(int argc, char **argv)
{
    assert(argc == 3);
    kct_audio_controllers audio = {0};
    audio.initialized = true;
    audio.configuration.output_enabled = true;
    audio.configuration.bits_per_sample = 16u;
    audio.configuration.sample_rate_hertz = 44100u;
    audio.configuration.channels = 2u;

    size_t mp3_len = 0u;
    size_t ogg_len = 0u;
    uint8_t *mp3 = read_fixture(argv[1], &mp3_len);
    uint8_t *ogg = read_fixture(argv[2], &ogg_len);
    assert((mp3[0] == 0xffu && (mp3[1] & 0xe0u) == 0xe0u) ||
        memcmp(mp3, "ID3", 3u) == 0);
    assert(memcmp(ogg, "OggS", 4u) == 0);

    // Both formats stream without whole-file PCM storage or an SD card.
    reset_case();
    assert(kct_audio_test_play_compressed(&audio, mp3, mp3_len,
        KCT_AUDIO_TEST_FORMAT_MP3) == ESP_OK);
    assert(bytes_sent > 0u && decode_calls > 1u);
    assert(open_count == close_count);
    reset_case();
    output_too_small = true;
    partial_write = true;
    assert(kct_audio_test_play_compressed(&audio, ogg, ogg_len,
        KCT_AUDIO_TEST_FORMAT_OGG) == ESP_OK);
    assert(bytes_sent > 0u && decode_calls > 1u);
    assert(open_count == close_count);
    assert(register_count == 1u);

    // A previously mounted VFS path uses the same streaming decoder.
    reset_case();
    assert(kct_audio_test_play_compressed_file(&audio, argv[1],
        KCT_AUDIO_TEST_FORMAT_MP3) == ESP_OK);
    assert(bytes_sent > 0u && open_count == close_count);

    reset_case();
    invalid_info = true;
    assert(kct_audio_test_play_compressed(&audio, mp3, mp3_len,
        KCT_AUDIO_TEST_FORMAT_MP3) == ESP_ERR_NOT_SUPPORTED);
    assert(bytes_sent == 0u && open_count == close_count);

    reset_case();
    fail_decode = true;
    assert(kct_audio_test_play_compressed(&audio, mp3, mp3_len,
        KCT_AUDIO_TEST_FORMAT_MP3) == ESP_ERR_INVALID_RESPONSE);
    assert(open_count == close_count);

    reset_case();
    fail_write = true;
    assert(kct_audio_test_play_compressed(&audio, mp3, mp3_len,
        KCT_AUDIO_TEST_FORMAT_MP3) == ESP_FAIL);
    assert(open_count == close_count);

    reset_case();
    stall_write = true;
    assert(kct_audio_test_play_compressed(&audio, mp3, mp3_len,
        KCT_AUDIO_TEST_FORMAT_MP3) == ESP_ERR_TIMEOUT);
    assert(open_count == close_count);

    reset_case();
    stall_decode = true;
    assert(kct_audio_test_play_compressed(&audio, mp3, mp3_len,
        KCT_AUDIO_TEST_FORMAT_MP3) == ESP_ERR_INVALID_RESPONSE);
    assert(open_count == close_count);

    reset_case();
    assert(kct_audio_test_play_compressed(&audio, NULL, 10u,
        KCT_AUDIO_TEST_FORMAT_MP3) == ESP_ERR_INVALID_ARG);
    assert(kct_audio_test_play_compressed(&audio, mp3, 0u,
        KCT_AUDIO_TEST_FORMAT_MP3) == ESP_ERR_INVALID_ARG);
    assert(kct_audio_test_play_compressed(&audio, mp3, mp3_len,
        (kct_audio_test_format)99) == ESP_ERR_INVALID_ARG);
    assert(kct_audio_test_play_compressed_file(&audio, "", 
        KCT_AUDIO_TEST_FORMAT_MP3) == ESP_ERR_INVALID_ARG);
    assert(kct_audio_test_play_compressed_file(&audio,
        "/no-such-audio-file.mp3", KCT_AUDIO_TEST_FORMAT_MP3) ==
        ESP_ERR_NOT_FOUND);
    assert(open_count == close_count);

    free(ogg);
    free(mp3);
    puts("PASS: compressed audio host playback and cleanup");
    return 0;
}

// End of file.
