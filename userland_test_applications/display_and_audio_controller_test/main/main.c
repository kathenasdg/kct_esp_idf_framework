///
/// @file main.c
///
/// @brief Draw RGB bands and demonstrate WAV, MP3 and Ogg I2S playback.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "audio_compressed.h"
#include "audio_wav.h"
#include "kct_audio_controllers.h"
#include "kct_display_controllers.h"

// ESP-IDF embeds all three recordings in flash; no SD card is needed.
extern const uint8_t _binary_test_chime_wav_start[];
extern const uint8_t _binary_test_chime_wav_end[];
extern const uint8_t _binary_test_chime_mp3_start[];
extern const uint8_t _binary_test_chime_mp3_end[];
extern const uint8_t _binary_test_chime_ogg_start[];
extern const uint8_t _binary_test_chime_ogg_end[];

/// @brief Fill the screen with complete red, green and blue RGB565 bands.
static esp_err_t draw_rgb_bands(kct_display_controllers *display)
{
    uint16_t width = 0u;
    uint16_t height = 0u;
    esp_err_t result = kct_display_controllers_get_dimensions(display,
        &width, &height);
    if(result != ESP_OK) {
        return result;
    }
    if(width == 0u || height < 3u) {
        return ESP_ERR_INVALID_SIZE;
    }

    const uint16_t colours[3] = {0xF800u, 0x07E0u, 0x001Fu};
    for(uint32_t band = 0u; band < 3u; band++) {
        // The end points are inclusive. Integer division assigns all rows,
        // including the remainder when the height is not divisible by three.
        const uint16_t first = (uint16_t)(
            (uint32_t)height * band / 3u);
        const uint16_t last = (uint16_t)(
            (uint32_t)height * (band + 1u) / 3u - 1u);
        result = kct_display_controllers_fill_rectangle(display, 0u,
            first, width - 1u, last, colours[band]);
        if(result != ESP_OK) {
            return result;
        }
    }
    return ESP_OK;
}

/// @brief Play one compressed flash recording after verifying its boundaries.
static esp_err_t play_compressed_clip(kct_audio_controllers *audio,
    const uint8_t *start, const uint8_t *end,
    kct_audio_test_format format)
{
    const uintptr_t first = (uintptr_t)start;
    const uintptr_t last = (uintptr_t)end;
    if(last <= first) {
        return ESP_ERR_INVALID_SIZE;
    }
    return kct_audio_test_play_compressed(audio, start,
        (size_t)(last - first), format);
}

/// @brief Display RGB bands, then sequentially test WAV, MP3 and Ogg audio.
void app_main(void)
{
    kct_display_controllers display = {0};
    kct_audio_controllers audio = {0};

    // Start the display using the selected device YAML, not hard-coded GPIOs.
    esp_err_t result =
        kct_display_controllers_initialize_from_build_profile(&display);
    if(result != ESP_OK) {
        printf("Display initialisation failed: %s\n", esp_err_to_name(result));
        return;
    }
    result = draw_rgb_bands(&display);
    if(result != ESP_OK) {
        printf("RGB band drawing failed: %s\n", esp_err_to_name(result));
        (void)kct_display_controllers_deinitialize(&display);
        return;
    }

    // Display and I2S share the selected board profile, but each controller
    // owns and cleans up its own resources. Unsupported audio is an error.
    result = kct_audio_controllers_initialize_from_build_profile(&audio);
    if(result == ESP_OK) {
        const uintptr_t start = (uintptr_t)_binary_test_chime_wav_start;
        const uintptr_t end = (uintptr_t)_binary_test_chime_wav_end;
        if(end <= start) {
            result = ESP_ERR_INVALID_SIZE;
        } else {
            // Short pause in front of first audio file played.
            vTaskDelay(pdMS_TO_TICKS(100u));
            printf("RGB bands shown; playing the built-in WAV clip.\n");
            result = kct_audio_test_play_wav(&audio,
                _binary_test_chime_wav_start, (size_t)(end - start));
        }
        if(result == ESP_OK) {
            // Pause between codecs so all queued PCM reaches the amplifier.
            vTaskDelay(pdMS_TO_TICKS(100u));
            printf("Playing the built-in MP3 clip.\n");
            result = play_compressed_clip(&audio,
                _binary_test_chime_mp3_start, _binary_test_chime_mp3_end,
                KCT_AUDIO_TEST_FORMAT_MP3);
        }
        if(result == ESP_OK) {
            vTaskDelay(pdMS_TO_TICKS(100u));
            printf("Playing the built-in Ogg Vorbis clip.\n");
            result = play_compressed_clip(&audio,
                _binary_test_chime_ogg_start, _binary_test_chime_ogg_end,
                KCT_AUDIO_TEST_FORMAT_OGG);
        }
        if(result == ESP_OK) {
            // Write returns when PCM reaches DMA, not necessarily when all
            // samples have left the I2S bus. The twelve 480-frame DMA blocks
            // hold up to 131 ms at 44.1 kHz, so allow a little more before
            // disabling the clock and amplifier to avoid truncating the tail.
            vTaskDelay(pdMS_TO_TICKS(200u));
        }
        const esp_err_t cleanup = kct_audio_controllers_deinitialize(&audio);
        if(result == ESP_OK) {
            result = cleanup;
        }
    }
    if(result != ESP_OK) {
        printf("Audio playback failed: %s\n", esp_err_to_name(result));
        (void)kct_display_controllers_deinitialize(&display);
        return;
    }

    // Keep the bands on screen after the clip finishes. Playback happens
    // once at startup; reset the board to repeat it.
    printf("Audio complete. RGB bands remain visible.\n");
    while(true) {
        vTaskDelay(pdMS_TO_TICKS(1000u));
    }
}

// End of file.
