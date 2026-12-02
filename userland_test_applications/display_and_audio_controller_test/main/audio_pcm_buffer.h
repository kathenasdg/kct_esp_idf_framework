///
/// @file audio_pcm_buffer.h
///
/// @brief Bounded producer/consumer PCM buffering for the audio example.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#include "kct_audio_controllers.h"

/// @brief A complete, frame-aligned PCM transfer owned by the block pool.
typedef struct {
    size_t length;
    uint8_t bytes[4096];
} kct_audio_test_pcm_block;

/// @brief State shared by a decoder/producer and the I2S writer task.
/// @details The queue transfers block pointers, so decoding may reuse its
/// output buffer.
/// The writer task is started only after the queue is filled or playback
/// finishes, giving short clips the same benefit as long recordings.
typedef struct {
    QueueHandle_t queue;
    QueueHandle_t free_blocks;
    kct_audio_test_pcm_block *pool;
    SemaphoreHandle_t finished;
    TaskHandle_t writer;
    kct_audio_controllers *audio;
    esp_err_t writer_result;
    size_t frame_size;
    bool started;
} kct_audio_test_pcm_output;

/// @brief Reserve five blocks, four queued (about 93 ms at 44.1 kHz).
/// @details DMA buffering remains independent of this software queue.
esp_err_t kct_audio_test_pcm_begin(kct_audio_test_pcm_output *output,
    kct_audio_controllers *audio);

/// @brief Copy complete PCM frames into the queue, waiting when it fills.
esp_err_t kct_audio_test_pcm_write(kct_audio_test_pcm_output *output,
    const uint8_t *pcm, size_t length);

/// @brief Deliver queued samples, join the writer and free all resources.
/// @details The producer's error takes precedence over any writer error.
esp_err_t kct_audio_test_pcm_finish(kct_audio_test_pcm_output *output,
    esp_err_t producer_result);

// End of file.
