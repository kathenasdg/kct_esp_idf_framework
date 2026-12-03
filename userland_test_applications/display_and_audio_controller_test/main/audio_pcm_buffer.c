///
/// @file audio_pcm_buffer.c
///
/// @brief Prefetch PCM while another task writes it into I2S DMA.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include "kct_resource_configuration.h"
#include "kct_task_configuration.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "audio_pcm_buffer.h"

/// @brief Number of whole PCM blocks reserved in the software queue.
// Four blocks provide 16 KiB of decoded PCM prefetch. The producer starts
// the writer when the queue fills, so no additional startup latency occurs.
enum { kct_audio_pcm_queue_blocks = 4 };

/// @brief Flush a whole queued block despite short frame-aligned writes.
static esp_err_t write_block(kct_audio_test_pcm_output *output,
    const kct_audio_test_pcm_block *block)
{
    size_t offset = 0u;
    while(offset < block->length) {
        size_t written = 0u;
        const size_t remaining = block->length - offset;
        const esp_err_t result = kct_audio_controllers_write(output->audio,
            block->bytes + offset, remaining, &written, 1000u);
        if(written > remaining || written % output->frame_size != 0u) {
            return ESP_FAIL;
        }
        if(result != ESP_OK) {
            return result;
        }
        if(written == 0u) {
            return ESP_ERR_TIMEOUT;
        }
        offset += written;
    }
    return ESP_OK;
}

/// @brief Consume blocks until the end marker, then notify the producer.
/// @details FreeRTOS mandates a void-pointer argument for task entry points.
static void writer_task(void *argument)
{
    kct_audio_test_pcm_output *output = argument;
    kct_audio_test_pcm_block *block = NULL;
    esp_err_t result = ESP_OK;
    while(xQueueReceive(output->queue, &block, portMAX_DELAY) == pdTRUE) {
        if(block == NULL) {
            break;
        }
        // After a failed write, keep draining to unblock the producer.
        // The first write error is reported once both tasks have joined.
        if(result == ESP_OK) {
            result = write_block(output, block);
        }
        (void)xQueueSend(output->free_blocks, &block, portMAX_DELAY);
    }
    output->writer_result = result;
    xSemaphoreGive(output->finished);
    vTaskDelete(NULL);
}

/// @brief Start the writer after prefetching, avoiding empty-start DMA.
static esp_err_t start_writer(kct_audio_test_pcm_output *output)
{
    if(output->started) {
        return ESP_OK;
    }
    // The pool owns the PCM payload, not the writer task stack.
    if(xTaskCreatePinnedToCore(writer_task, "kct_audio_pcm",
        KCT_AUDIO_WRITER_STACK_BYTES, output, 5u, &output->writer,
        kct_task_configuration_resolve_core(KCT_AUDIO_WRITER_TASK_CORE)) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    output->started = true;
    return ESP_OK;
}

/// @brief Allocate a bounded PCM queue, separate from the I2S DMA heap.
esp_err_t kct_audio_test_pcm_begin(kct_audio_test_pcm_output *output,
    kct_audio_controllers *audio)
{
    if(output == NULL || audio == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if(!audio->initialized || !audio->configuration.output_enabled) {
        return ESP_ERR_INVALID_STATE;
    }
    const size_t frame_size = (size_t)audio->configuration.channels *
        (size_t)(audio->configuration.bits_per_sample / 8u);
    if(frame_size == 0u || frame_size > 4096u ||
        4096u % frame_size != 0u) {
        return ESP_ERR_NOT_SUPPORTED;
    }
    *output = (kct_audio_test_pcm_output){0};
    output->queue = xQueueCreate(kct_audio_pcm_queue_blocks,
        sizeof(kct_audio_test_pcm_block *));
    if(output->queue == NULL) {
        return ESP_ERR_NO_MEM;
    }
    const size_t pool_count = kct_audio_pcm_queue_blocks + 1u;
    output->free_blocks = xQueueCreate(pool_count,
        sizeof(kct_audio_test_pcm_block *));
    output->pool = malloc(pool_count * sizeof(*output->pool));
    output->finished = xSemaphoreCreateBinary();
    if(output->free_blocks == NULL || output->pool == NULL ||
        output->finished == NULL) {
        if(output->free_blocks != NULL) vQueueDelete(output->free_blocks);
        if(output->finished != NULL) vSemaphoreDelete(output->finished);
        free(output->pool);
        vQueueDelete(output->queue);
        *output = (kct_audio_test_pcm_output){0};
        return ESP_ERR_NO_MEM;
    }
    for(size_t i = 0u; i < pool_count; i++) {
        kct_audio_test_pcm_block *block = &output->pool[i];
        (void)xQueueSend(output->free_blocks, &block, 0u);
    }
    output->audio = audio;
    output->frame_size = frame_size;
    return ESP_OK;
}

/// @brief Copy samples into the queue, starting playback on first backpressure.
esp_err_t kct_audio_test_pcm_write(kct_audio_test_pcm_output *output,
    const uint8_t *pcm, size_t length)
{
    if(output == NULL || output->queue == NULL || pcm == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if(length == 0u || length % output->frame_size != 0u) {
        return ESP_ERR_INVALID_SIZE;
    }
    size_t offset = 0u;
    while(offset < length) {
        kct_audio_test_pcm_block *block = NULL;
        if(xQueueReceive(output->free_blocks, &block, 0u) != pdTRUE) {
            const esp_err_t result = start_writer(output);
            if(result != ESP_OK) return result;
            if(xQueueReceive(output->free_blocks, &block,
                pdMS_TO_TICKS(5000u)) != pdTRUE) return ESP_ERR_TIMEOUT;
        }
        block->length = length - offset;
        if(block->length > sizeof(block->bytes)) {
            block->length = sizeof(block->bytes);
        }
        memcpy(block->bytes, pcm + offset, block->length);
        const size_t count = block->length;
        if(xQueueSend(output->queue, &block, 0u) != pdTRUE) {
            const esp_err_t result = start_writer(output);
            if(result != ESP_OK) {
                (void)xQueueSend(output->free_blocks, &block, 0u);
                return result;
            }
            if(xQueueSend(output->queue, &block,
                pdMS_TO_TICKS(5000u)) != pdTRUE) {
                (void)xQueueSend(output->free_blocks, &block, 0u);
                return ESP_ERR_TIMEOUT;
            }
        }
        // The writer may already have returned the block to the pool.
        offset += count;
    }
    return ESP_OK;
}

/// @brief Drain prefetched audio and join before releasing queued storage.
esp_err_t kct_audio_test_pcm_finish(kct_audio_test_pcm_output *output,
    esp_err_t producer_result)
{
    if(output == NULL || output->queue == NULL) {
        return producer_result;
    }
    esp_err_t result = producer_result;
    // If the producer failed before playback started, discard prefetched
    // blocks rather than unexpectedly playing part of a rejected recording.
    if(!output->started && result != ESP_OK) {
        // No task owns the queue or completion semaphore in this case.
    } else if(start_writer(output) == ESP_OK) {
        // An empty block terminates the consumer after preceding audio.
        kct_audio_test_pcm_block *end = NULL;
        if(xQueueSend(output->queue, &end,
            portMAX_DELAY) != pdTRUE) {
            if(result == ESP_OK) {
                result = ESP_FAIL;
            }
        } else {
            // Each I2S transfer has a timeout; wait for its final outcome.
            (void)xSemaphoreTake(output->finished, portMAX_DELAY);
            if(result == ESP_OK) {
                result = output->writer_result;
            }
        }
    } else if(result == ESP_OK) {
        result = ESP_ERR_NO_MEM;
    }
    vQueueDelete(output->queue);
    vSemaphoreDelete(output->finished);
    vQueueDelete(output->free_blocks);
    free(output->pool);
    *output = (kct_audio_test_pcm_output){0};
    return result;
}

// End of file.
