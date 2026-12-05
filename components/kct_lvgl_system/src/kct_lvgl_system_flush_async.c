///
/// @file kct_lvgl_system_flush_async.c
///
/// @brief Asynchronous serial display flush implementation.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

#include "esp_heap_caps.h"

#include "kct_resource_configuration.h"
#include "kct_task_configuration.h"
#include "kct_lvgl_system_flush_internal.h"

// Single active LVGL instance: compile the worker out of ordinary builds.
typedef struct {
    kct_display_controllers *display;
    const uint16_t *pixels;
    uint16_t x1, y1, x2, y2;
    size_t count;
} kct_lvgl_flush_job;

static struct {
    QueueHandle_t queue;
    SemaphoreHandle_t complete;
    uint8_t *second_buffer;
    esp_err_t result;
    kct_lvgl_system *ui;
    bool pending;
    bool native;
    kct_display_controllers_transfer transfer;
    uint8_t *native_pixels;
    size_t native_bytes;
} kct_lvgl_async;

/// @brief Worker touches hardware only; LVGL remains owned by its task.
static void kct_lvgl_system_flush_worker(void *argument)
{
    (void)argument;
    kct_lvgl_flush_job job;
    while(xQueueReceive(kct_lvgl_async.queue, &job, portMAX_DELAY) == pdTRUE) {
        if(job.pixels == NULL) {
            break;
        }

        kct_lvgl_async.result = kct_display_controllers_draw_rgb565(
            job.display, job.x1, job.y1, job.x2, job.y2,
            job.pixels, job.count);
        xSemaphoreGive(kct_lvgl_async.complete);
    }
    xSemaphoreGive(kct_lvgl_async.complete);
    vTaskDelete(NULL);
}

/// @brief Convert RGB565 between native little endian and panel byte order.
static void kct_lvgl_system_swap_pixels(uint8_t *pixels, size_t bytes)
{
    for(size_t i = 0u; i < bytes; i += 2u) {
        const uint8_t first = pixels[i];
        pixels[i] = pixels[i + 1u];
        pixels[i + 1u] = first;
    }
}

/// @brief Join the outstanding flush before LVGL reuses its source buffer.
void kct_lvgl_system_wait_for_flush(lv_display_t *display)
{
    if(!kct_lvgl_async.pending) {
        return;
    }

    if(kct_lvgl_async.native) {
        // LVGL's wait callback cannot return an error or leave its buffer borrowed.
        // Never release memory on a failed collection. Yield and retry, even on teardown.
        esp_err_t result;
        do {
            result = kct_display_controllers_transfer_wait(kct_lvgl_async.ui->display,
                portMAX_DELAY);
            if(result != ESP_OK) {
                if(kct_lvgl_async.ui->last_error == ESP_OK) {
                    kct_lvgl_async.ui->last_error = result;
                }
                vTaskDelay(1u);
            }
        } while(result != ESP_OK);
        kct_lvgl_system_swap_pixels(kct_lvgl_async.native_pixels, kct_lvgl_async.native_bytes);
        kct_lvgl_async.native_pixels = NULL;
        kct_lvgl_async.native_bytes = 0u;
        kct_lvgl_async.result = ESP_OK;
    } else {
        (void)xSemaphoreTake(kct_lvgl_async.complete, portMAX_DELAY);
    }
    kct_lvgl_async.pending = false;

    kct_lvgl_system *ui = kct_lvgl_async.ui;
    if(ui != NULL && ui->last_error == ESP_OK) {
        ui->last_error = kct_lvgl_async.result;
    }

    lv_display_flush_ready(display);
}

/// @brief Prefer two small DMA-capable LVGL buffers without a flush worker.
static bool kct_lvgl_system_start_native_flush(kct_lvgl_system *ui)
{
    if(!KCT_DISPLAY_NATIVE_ASYNC || ui->display->qspi_device == NULL) {
        return false;
    }

    const size_t row_bytes = (size_t)ui->display->active_width_pixels * 2u;
    const size_t limit = ui->display->configuration.bus == KCT_DISPLAY_CONTROLLERS_BUS_QSPI ?
        KCT_QSPI_CONFIGURED_CHUNK_BYTES : KCT_SPI_CHUNK_BYTES;
    size_t bytes = ui->draw_buffer_bytes < limit ? ui->draw_buffer_bytes : limit;
    bytes -= bytes % row_bytes;
    if(bytes == 0u || lv_draw_buf_width_to_stride(ui->display->active_width_pixels,
        LV_COLOR_FORMAT_RGB565) != row_bytes) {
            return false;
    }

    const unsigned int caps = MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
    uint8_t *first = heap_caps_malloc(bytes, caps);
    uint8_t *second = heap_caps_malloc(bytes, caps);
    if(first == NULL || second == NULL || ((uintptr_t)first & 3u) != 0u ||
        ((uintptr_t)second & 3u) != 0u ||
        lv_draw_buf_align(first, LV_COLOR_FORMAT_RGB565) != first ||
        lv_draw_buf_align(second, LV_COLOR_FORMAT_RGB565) != second) {
            if(first != NULL) heap_caps_free(first);
            if(second != NULL) heap_caps_free(second);
            return false;
    }
    uint8_t *old = ui->draw_buffer;
    ui->draw_buffer = first;
    ui->draw_buffer_bytes = bytes;
    kct_lvgl_async.second_buffer = second;
    kct_lvgl_async.ui = ui;
    kct_lvgl_async.native = true;
    lv_display_set_buffers(ui->lvgl_display, first, second, bytes, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_wait_cb(ui->lvgl_display, kct_lvgl_system_wait_for_flush);
    heap_caps_free(old);

    return true;
}

/// @brief Prefer native DMA, then a worker, then one synchronous buffer.
void kct_lvgl_system_start_flush_worker(kct_lvgl_system *ui)
{
    if(ui->display->configuration.bus != KCT_DISPLAY_CONTROLLERS_BUS_QSPI &&
        ui->display->configuration.bus !=
            KCT_DISPLAY_CONTROLLERS_BUS_HARDWARE_SPI) {
        return;
    }

    if(kct_lvgl_system_start_native_flush(ui)) {
        return;
    }

    kct_lvgl_async.second_buffer = heap_caps_malloc(ui->draw_buffer_bytes,
        (KCT_LVGL_INTERNAL_FIRST ? MALLOC_CAP_INTERNAL :
            MALLOC_CAP_SPIRAM) | MALLOC_CAP_8BIT);
    if(kct_lvgl_async.second_buffer == NULL) {
        kct_lvgl_async.second_buffer = heap_caps_malloc(ui->draw_buffer_bytes,
            MALLOC_CAP_8BIT);
    }
    if(kct_lvgl_async.second_buffer == NULL) {
        return;
    }

    kct_lvgl_async.queue = xQueueCreate(1u, sizeof(kct_lvgl_flush_job));
    kct_lvgl_async.complete = xSemaphoreCreateBinary();
    if(kct_lvgl_async.queue == NULL || kct_lvgl_async.complete == NULL ||
        xTaskCreatePinnedToCore(kct_lvgl_system_flush_worker, "kct_lvgl_flush", 4096u, NULL, 5u,
            NULL, kct_task_configuration_resolve_core(KCT_LVGL_FLUSH_TASK_CORE)) != pdPASS) {
                if(kct_lvgl_async.queue != NULL) {
                    vQueueDelete(kct_lvgl_async.queue);
                }

                if(kct_lvgl_async.complete != NULL) {
                    vSemaphoreDelete(kct_lvgl_async.complete);
                }
                heap_caps_free(kct_lvgl_async.second_buffer);
                memset(&kct_lvgl_async, 0, sizeof(kct_lvgl_async));
                return;
    }

    kct_lvgl_async.ui = ui;
    lv_display_set_buffers(ui->lvgl_display, ui->draw_buffer, kct_lvgl_async.second_buffer,
        ui->draw_buffer_bytes, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_wait_cb(ui->lvgl_display, kct_lvgl_system_wait_for_flush);
}

/// @brief Drain native DMA or join the worker before deleting LVGL or its buffers.
void kct_lvgl_system_stop_flush_worker(kct_lvgl_system *ui)
{
    if(kct_lvgl_async.native) {
        kct_lvgl_system_wait_for_flush(ui->lvgl_display);
        return;
    }

    if(kct_lvgl_async.queue == NULL) {
        return;
    }

    kct_lvgl_system_wait_for_flush(ui->lvgl_display);
    const kct_lvgl_flush_job stop = {0};
    (void)xQueueSend(kct_lvgl_async.queue, &stop, portMAX_DELAY);
    (void)xSemaphoreTake(kct_lvgl_async.complete, portMAX_DELAY);
    vQueueDelete(kct_lvgl_async.queue);
    vSemaphoreDelete(kct_lvgl_async.complete);
    // LVGL's display object must be deleted before freeing its draw memory.
    // release_lvgl_objects frees the second buffer after deleting display.
    kct_lvgl_async.queue = NULL;
    kct_lvgl_async.complete = NULL;
}

void kct_lvgl_system_release_flush_buffer(void)
{
    if(kct_lvgl_async.second_buffer != NULL) {
        heap_caps_free(kct_lvgl_async.second_buffer);
        memset(&kct_lvgl_async, 0, sizeof(kct_lvgl_async));
    }
}

bool kct_lvgl_system_submit_flush(kct_lvgl_system *ui,
    const lv_area_t *area, const uint16_t *pixels, size_t width, size_t height)
{
    if(kct_lvgl_async.native) {
        // Only mutate the two LVGL-owned partial draw buffers, never external memory.
        if(pixels != (const uint16_t *)ui->draw_buffer &&
            pixels != (const uint16_t *)kct_lvgl_async.second_buffer) return false;
        if(height > ui->draw_buffer_bytes / 2u / width) return false;
        const size_t bytes = width * height * 2u;
        if((bytes & 3u) != 0u || lv_draw_buf_width_to_stride(width,
            LV_COLOR_FORMAT_RGB565) != width * 2u) return false;
        uint8_t *wire_pixels = (uint8_t *)pixels;
        kct_lvgl_system_swap_pixels(wire_pixels, bytes);
    
        esp_err_t result = kct_display_controllers_transfer_submit(ui->display,
            (uint16_t)area->x1, (uint16_t)area->y1, (uint16_t)area->x2,
            (uint16_t)area->y2, wire_pixels, bytes, &kct_lvgl_async.transfer);
        if(result == ESP_OK) {
            kct_lvgl_async.native_pixels = wire_pixels;
            kct_lvgl_async.native_bytes = bytes;
            kct_lvgl_async.pending = true;
            return true;
        }
    
        kct_lvgl_system_swap_pixels(wire_pixels, bytes);
        // Admission failure leaves no queued transfer. Use the ordinary drawing path
        // for unsupported buffers or transient queue pressure; report other errors.
        if(result == ESP_ERR_INVALID_ARG || result == ESP_ERR_INVALID_SIZE ||
            result == ESP_ERR_NOT_SUPPORTED || result == ESP_ERR_TIMEOUT) {
                return false;
        }

        ui->last_error = result;
        lv_display_flush_ready(ui->lvgl_display);

        return true;
    }

    if(kct_lvgl_async.queue != NULL) {
        const kct_lvgl_flush_job job = {
            .display = ui->display, .pixels = pixels,
            .x1 = (uint16_t)area->x1, .y1 = (uint16_t)area->y1,
            .x2 = (uint16_t)area->x2, .y2 = (uint16_t)area->y2,
            .count = width * height
        };

        if(xQueueSend(kct_lvgl_async.queue, &job,
            portMAX_DELAY) == pdTRUE) {
            kct_lvgl_async.pending = true;
            return true;
        }

        ui->last_error = ESP_FAIL;
        lv_display_flush_ready(ui->lvgl_display);
        return true;
    }

    return false;
}

// End of file.
