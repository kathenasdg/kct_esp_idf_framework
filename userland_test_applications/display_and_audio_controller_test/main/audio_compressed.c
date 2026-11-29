///
/// @file audio_compressed.c
///
/// @brief Bounded MP3 and Ogg Vorbis decode-and-playback for the audio demo.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_audio_dec_default.h"
#include "esp_audio_simple_dec.h"
#include "esp_audio_simple_dec_default.h"

#include "audio_compressed.h"
#include "audio_pcm_buffer.h"

/// @brief A caller-owned data source; exactly one of data or file is active.
typedef struct {
    const uint8_t *data;
    size_t length;
    size_t offset;
    FILE *file;
} kct_audio_test_source;

/// @brief Read from flash or VFS without ever buffering the whole recording.
static size_t source_read(kct_audio_test_source *source, uint8_t *buffer,
    size_t capacity, bool *end_of_source, bool *io_error)
{
    if(source->file != NULL) {
        const size_t count = fread(buffer, 1u, capacity, source->file);
        *io_error = ferror(source->file) != 0;
        *end_of_source = feof(source->file) != 0;
        return count;
    }
    size_t count = source->length - source->offset;
    if(count > capacity) {
        count = capacity;
    }
    if(count != 0u) {
        memcpy(buffer, source->data + source->offset, count);
        source->offset += count;
    }
    *end_of_source = source->offset == source->length;
    return count;
}

/// @brief Refuse formats the profile's fixed I2S slot layout cannot play.
static esp_err_t check_audio_format(const kct_audio_controllers *audio,
    const esp_audio_simple_dec_info_t *info)
{
    if(info->sample_rate != audio->configuration.sample_rate_hertz ||
        info->channel != audio->configuration.channels ||
        info->bits_per_sample != audio->configuration.bits_per_sample ||
        info->bits_per_sample != 16u) {
        return ESP_ERR_NOT_SUPPORTED;
    }
    return ESP_OK;
}

/// @brief Choose the matching registered simple decoder for this container.
static esp_audio_simple_dec_type_t decoder_type(kct_audio_test_format format)
{
    if(format == KCT_AUDIO_TEST_FORMAT_MP3) {
        return ESP_AUDIO_SIMPLE_DEC_TYPE_MP3;
    }
    if(format == KCT_AUDIO_TEST_FORMAT_OGG) {
        return ESP_AUDIO_SIMPLE_DEC_TYPE_OGG;
    }
    return ESP_AUDIO_SIMPLE_DEC_TYPE_NONE;
}

/// @brief Register shared decoders once for the lifetime of this application.
/// @details The registry is process-global, so unregistering a default codec
/// after one clip could invalidate another component's decoder instance.
static esp_err_t prepare_decoders(void)
{
    static bool registered = false;
    if(registered) {
        return ESP_OK;
    }
    if(esp_audio_dec_register_default() != ESP_AUDIO_ERR_OK) {
        return ESP_FAIL;
    }
    if(esp_audio_simple_dec_register_default() != ESP_AUDIO_ERR_OK) {
        esp_audio_dec_unregister_default();
        return ESP_FAIL;
    }
    registered = true;
    return ESP_OK;
}

/// @brief Grow an insufficient decoder PCM buffer up to a fixed safety limit.
static esp_err_t grow_output(uint8_t **buffer, size_t *capacity,
    uint32_t requested)
{
    if(requested <= *capacity || requested > 65536u) {
        return ESP_ERR_INVALID_SIZE;
    }
    uint8_t *replacement = realloc(*buffer, requested);
    if(replacement == NULL) {
        return ESP_ERR_NO_MEM;
    }
    *buffer = replacement;
    *capacity = requested;
    return ESP_OK;
}

/// @brief Process a stream with a bounded compressed-input staging buffer.
static esp_err_t play_source(kct_audio_controllers *audio,
    kct_audio_test_source *source, kct_audio_test_format format)
{
    if(audio == NULL || source == NULL || decoder_type(format) ==
        ESP_AUDIO_SIMPLE_DEC_TYPE_NONE) {
        return ESP_ERR_INVALID_ARG;
    }
    if(!audio->initialized || !audio->configuration.output_enabled) {
        return ESP_ERR_INVALID_STATE;
    }
    if(audio->configuration.bits_per_sample != 16u ||
        audio->configuration.channels == 0u ||
        audio->configuration.channels > 2u) {
        return ESP_ERR_NOT_SUPPORTED;
    }
    esp_err_t result = prepare_decoders();
    if(result != ESP_OK) {
        return result;
    }
    const esp_audio_simple_dec_type_t type = decoder_type(format);
    if(esp_audio_simple_check_audio_type(type) != ESP_AUDIO_ERR_OK) {
        return ESP_ERR_NOT_SUPPORTED;
    }
    esp_audio_simple_dec_cfg_t config = {
        .dec_type = type,
        .use_frame_dec = false
    };
    esp_audio_simple_dec_handle_t decoder = NULL;
    if(esp_audio_simple_dec_open(&config, &decoder) != ESP_AUDIO_ERR_OK ||
        decoder == NULL) {
        return ESP_FAIL;
    }

    // Both buffers live in heap, not on the relatively small ESP32 task stack.
    // Keep compressed data that the parser has not consumed between calls.
    // The parser receives 4 KiB windows and retains unconsumed bytes.
    // A 16 KiB window provides four reads of look-ahead without the former
    // 64 KiB fixed reservation. The buffer grows for larger frames.
    size_t input_capacity = 16384u;
    size_t output_capacity = 8192u;
    kct_audio_test_pcm_output buffered = {0};
    uint8_t *input = malloc(input_capacity);
    uint8_t *output = malloc(output_capacity);
    if(input == NULL || output == NULL) {
        result = ESP_ERR_NO_MEM;
        goto cleanup;
    }
    // Prefetch decoded PCM while a separate worker services I2S. The queue
    // is bounded and copies samples before the decoder reuses its buffer.
    result = kct_audio_test_pcm_begin(&buffered, audio);
    if(result != ESP_OK) {
        goto cleanup;
    }
    size_t pending = 0u;
    size_t decoded_total = 0u;
    unsigned int stalled = 0u;
    bool eof = false;
    bool read_more = true;
    for(;;) {
        if(read_more && !eof) {
            bool io_error = false;
            // Most compressed frames fit 16 KiB. An unusually large
            // frame may need more look-ahead; grow only in that case and
            // retain the previous 64 KiB maximum for valid recordings.
            if(pending == input_capacity) {
                if(input_capacity >= 65536u) {
                    result = ESP_ERR_INVALID_SIZE;
                    break;
                }
                size_t larger = input_capacity * 2u;
                uint8_t *replacement = realloc(input, larger);
                if(replacement == NULL) {
                    result = ESP_ERR_NO_MEM;
                    break;
                }
                input = replacement;
                input_capacity = larger;
            }
            size_t request = input_capacity - pending;
            if(request > 4096u) {
                request = 4096u;
            }
            pending += source_read(source, input + pending, request,
                &eof, &io_error);
            if(io_error) {
                result = ESP_FAIL;
                break;
            }
            read_more = false;
        }
        esp_audio_simple_dec_raw_t raw = {
            .buffer = input,
            .len = (uint32_t)pending,
            .eos = eof
        };
        esp_audio_simple_dec_out_t frame = {
            .buffer = output,
            .len = (uint32_t)output_capacity
        };
        const esp_audio_err_t status = esp_audio_simple_dec_process(
            decoder, &raw, &frame);
        if(status == ESP_AUDIO_ERR_BUFF_NOT_ENOUGH) {
            result = grow_output(&output, &output_capacity,
                frame.needed_size);
            if(result != ESP_OK) {
                break;
            }
            continue;
        }
        if(raw.consumed > pending ||
            frame.decoded_size > output_capacity) {
            result = ESP_ERR_INVALID_RESPONSE;
            break;
        }
        if(status != ESP_AUDIO_ERR_OK &&
            status != ESP_AUDIO_ERR_DATA_LACK) {
            result = ESP_ERR_INVALID_RESPONSE;
            break;
        }
        if(frame.decoded_size != 0u) {
            esp_audio_simple_dec_info_t info = {0};
            if(esp_audio_simple_dec_get_info(decoder, &info) !=
                ESP_AUDIO_ERR_OK) {
                result = ESP_ERR_INVALID_RESPONSE;
                break;
            }
            result = check_audio_format(audio, &info);
            if(result != ESP_OK) {
                break;
            }
            result = kct_audio_test_pcm_write(&buffered, output,
                frame.decoded_size);
            if(result != ESP_OK) {
                break;
            }
            decoded_total += frame.decoded_size;
        }
        if(raw.consumed != 0u) {
            pending -= raw.consumed;
            memmove(input, input + raw.consumed, pending);
        }
        if(raw.consumed == 0u && frame.decoded_size == 0u) {
            if(eof) {
                // The final zero-length drain is normal. A non-empty stalled
                // tail indicates an incomplete or malformed compressed file.
                result = pending == 0u && decoded_total != 0u ? ESP_OK :
                    ESP_ERR_INVALID_RESPONSE;
                break;
            }
            read_more = true;
        } else {
            read_more = pending == 0u;
        }
        if(raw.consumed == 0u) {
            stalled++;
            if(stalled > 32u) {
                result = ESP_ERR_INVALID_RESPONSE;
                break;
            }
        } else {
            stalled = 0u;
        }
    }
cleanup:
    // Wait for every enqueued PCM block before releasing the decoder or
    // returning to a caller that might disable the I2S clock.
    result = kct_audio_test_pcm_finish(&buffered, result);
    free(output);
    free(input);
    esp_audio_simple_dec_close(decoder);
    return result;
}

/// @brief Decode one flash-resident MP3 or Ogg recording.
esp_err_t kct_audio_test_play_compressed(kct_audio_controllers *audio,
    const uint8_t *encoded, size_t length, kct_audio_test_format format)
{
    if(encoded == NULL || length == 0u) {
        return ESP_ERR_INVALID_ARG;
    }
    kct_audio_test_source source = {
        .data = encoded,
        .length = length
    };
    return play_source(audio, &source, format);
}

/// @brief Stream from a mounted VFS path, always releasing the file handle.
esp_err_t kct_audio_test_play_compressed_file(kct_audio_controllers *audio,
    const char *path, kct_audio_test_format format)
{
    if(path == NULL || path[0] == '\0') {
        return ESP_ERR_INVALID_ARG;
    }
    FILE *file = fopen(path, "rb");
    if(file == NULL) {
        return ESP_ERR_NOT_FOUND;
    }
    kct_audio_test_source source = {.file = file};
    const esp_err_t result = play_source(audio, &source, format);
    (void)fclose(file);
    return result;
}

// End of file.
