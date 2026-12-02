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
} kct_lvgl_async;

/// @brief Worker touches hardware only; LVGL remains owned by its task.
static void kct_lvgl_system_flush_worker(void *argument)
{
    (void)argument;
    kct_lvgl_flush_job job;
    while(xQueueReceive(kct_lvgl_async.queue, &job, portMAX_DELAY) == pdTRUE) {
        if(job.pixels == NULL) break;
        kct_lvgl_async.result = kct_display_controllers_draw_rgb565(
            job.display, job.x1, job.y1, job.x2, job.y2,
            job.pixels, job.count);
        xSemaphoreGive(kct_lvgl_async.complete);
    }
    xSemaphoreGive(kct_lvgl_async.complete);
    vTaskDelete(NULL);
}

/// @brief Join the outstanding flush before LVGL reuses its source buffer.
void kct_lvgl_system_wait_for_flush(lv_display_t *display)
{
    if(!kct_lvgl_async.pending) return;
    (void)xSemaphoreTake(kct_lvgl_async.complete, portMAX_DELAY);
    kct_lvgl_async.pending = false;
    kct_lvgl_system *ui = kct_lvgl_async.ui;
    if(ui != NULL && ui->last_error == ESP_OK) {
        ui->last_error = kct_lvgl_async.result;
    }
    lv_display_flush_ready(display);
}

/// @brief Optional double buffer. Fall back to one synchronous buffer.
void kct_lvgl_system_start_flush_worker(kct_lvgl_system *ui)
{
    if(ui->display->configuration.bus != KCT_DISPLAY_CONTROLLERS_BUS_QSPI &&
        ui->display->configuration.bus !=
            KCT_DISPLAY_CONTROLLERS_BUS_HARDWARE_SPI) {
        return;
    }
    kct_lvgl_async.second_buffer = heap_caps_malloc(ui->draw_buffer_bytes,
        (KCT_LVGL_INTERNAL_FIRST ? MALLOC_CAP_INTERNAL :
            MALLOC_CAP_SPIRAM) | MALLOC_CAP_8BIT);
    if(kct_lvgl_async.second_buffer == NULL) {
        kct_lvgl_async.second_buffer = heap_caps_malloc(ui->draw_buffer_bytes,
            MALLOC_CAP_8BIT);
    }
    if(kct_lvgl_async.second_buffer == NULL) return;
    kct_lvgl_async.queue = xQueueCreate(1u, sizeof(kct_lvgl_flush_job));
    kct_lvgl_async.complete = xSemaphoreCreateBinary();
    if(kct_lvgl_async.queue == NULL || kct_lvgl_async.complete == NULL ||
        xTaskCreate(kct_lvgl_system_flush_worker, "kct_lvgl_flush", 4096u,
            NULL, 5u, NULL) != pdPASS) {
        if(kct_lvgl_async.queue != NULL) vQueueDelete(kct_lvgl_async.queue);
        if(kct_lvgl_async.complete != NULL) {
            vSemaphoreDelete(kct_lvgl_async.complete);
        }
        heap_caps_free(kct_lvgl_async.second_buffer);
        memset(&kct_lvgl_async, 0, sizeof(kct_lvgl_async));
        return;
    }
    kct_lvgl_async.ui = ui;
    lv_display_set_buffers(ui->lvgl_display, ui->draw_buffer,
        kct_lvgl_async.second_buffer, ui->draw_buffer_bytes,
        LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_wait_cb(ui->lvgl_display,
        kct_lvgl_system_wait_for_flush);
}

/// @brief Stop and join the worker before deleting LVGL or its buffers.
void kct_lvgl_system_stop_flush_worker(kct_lvgl_system *ui)
{
    if(kct_lvgl_async.queue == NULL) return;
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
