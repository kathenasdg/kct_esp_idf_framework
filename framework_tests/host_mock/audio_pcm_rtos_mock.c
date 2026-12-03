///
/// @file audio_pcm_rtos_mock.c
///
/// @brief Thread-safe FreeRTOS queue and task doubles for PCM playback tests.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <pthread.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

// Expose measurable prefill and deterministic allocation failures to tests.
static size_t peak_queue_depth;
static bool fail_next_queue;
static bool fail_next_task;
static int last_task_core = -1;

int kct_rtos_mock_last_task_core(void)
{
    return last_task_core;
}

size_t kct_audio_mock_peak_queue_depth(void)
{
    return peak_queue_depth;
}

void kct_audio_mock_fail_next_queue_create(void)
{
    fail_next_queue = true;
}

void kct_audio_mock_fail_next_task_create(void)
{
    fail_next_task = true;
}

struct kct_mock_queue {
    pthread_mutex_t lock;
    pthread_cond_t available;
    pthread_cond_t space;
    uint8_t *items;
    size_t capacity;
    size_t item_size;
    size_t first;
    size_t count;
};

struct kct_mock_semaphore {
    pthread_mutex_t lock;
    pthread_cond_t signal;
    bool ready;
};

struct kct_mock_task_handle {
    int marker;
};

/// @brief Build an absolute deadline for bounded host waits.
static struct timespec deadline(TickType_t ticks)
{
    struct timespec until = {0};
    (void)clock_gettime(CLOCK_REALTIME, &until);
    until.tv_sec += ticks / 1000u;
    until.tv_nsec += (long)(ticks % 1000u) * 1000000L;
    if(until.tv_nsec >= 1000000000L) {
        until.tv_sec++;
        until.tv_nsec -= 1000000000L;
    }
    return until;
}

QueueHandle_t xQueueCreate(unsigned int count, unsigned int item_size)
{
    if(fail_next_queue) {
        fail_next_queue = false;
        return NULL;
    }
    peak_queue_depth = 0u;
    if(count == 0u || item_size == 0u) {
        return NULL;
    }
    QueueHandle_t queue = calloc(1u, sizeof(*queue));
    if(queue == NULL) {
        return NULL;
    }
    queue->items = malloc((size_t)count * item_size);
    if(queue->items == NULL) {
        free(queue);
        return NULL;
    }
    queue->capacity = count;
    queue->item_size = item_size;
    (void)pthread_mutex_init(&queue->lock, NULL);
    (void)pthread_cond_init(&queue->available, NULL);
    (void)pthread_cond_init(&queue->space, NULL);
    return queue;
}

int xQueueSend(QueueHandle_t queue, const void *item, TickType_t ticks)
{
    if(queue == NULL || item == NULL) {
        return pdFALSE;
    }
    (void)pthread_mutex_lock(&queue->lock);
    const struct timespec until = deadline(ticks);
    while(queue->count == queue->capacity) {
        if(ticks == 0u || (ticks != portMAX_DELAY &&
            pthread_cond_timedwait(&queue->space, &queue->lock,
                &until) != 0)) {
            (void)pthread_mutex_unlock(&queue->lock);
            return pdFALSE;
        }
        if(ticks == portMAX_DELAY) {
            (void)pthread_cond_wait(&queue->space, &queue->lock);
        }
    }
    const size_t tail = (queue->first + queue->count) % queue->capacity;
    memcpy(queue->items + tail * queue->item_size, item,
        queue->item_size);
    queue->count++;
    if(queue->capacity == 4u && queue->count > peak_queue_depth) {
        peak_queue_depth = queue->count;
    }
    (void)pthread_cond_signal(&queue->available);
    (void)pthread_mutex_unlock(&queue->lock);
    return pdTRUE;
}

int xQueueOverwrite(QueueHandle_t queue, const void *item)
{
    if(queue == NULL || item == NULL || queue->capacity != 1u) return pdFALSE;
    (void)pthread_mutex_lock(&queue->lock);
    memcpy(queue->items, item, queue->item_size);
    queue->first = 0u;
    queue->count = 1u;
    (void)pthread_cond_signal(&queue->available);
    (void)pthread_mutex_unlock(&queue->lock);
    return pdTRUE;
}

int xQueueReceive(QueueHandle_t queue, void *item, TickType_t ticks)
{
    if(queue == NULL || item == NULL) {
        return pdFALSE;
    }
    (void)pthread_mutex_lock(&queue->lock);
    const struct timespec until = deadline(ticks);
    while(queue->count == 0u) {
        if(ticks == 0u || (ticks != portMAX_DELAY &&
            pthread_cond_timedwait(&queue->available, &queue->lock,
                &until) != 0)) {
            (void)pthread_mutex_unlock(&queue->lock);
            return pdFALSE;
        }
        if(ticks == portMAX_DELAY) {
            (void)pthread_cond_wait(&queue->available, &queue->lock);
        }
    }
    memcpy(item, queue->items + queue->first * queue->item_size,
        queue->item_size);
    queue->first = (queue->first + 1u) % queue->capacity;
    queue->count--;
    (void)pthread_cond_signal(&queue->space);
    (void)pthread_mutex_unlock(&queue->lock);
    return pdTRUE;
}

void vQueueDelete(QueueHandle_t queue)
{
    if(queue != NULL) {
        (void)pthread_mutex_destroy(&queue->lock);
        (void)pthread_cond_destroy(&queue->available);
        (void)pthread_cond_destroy(&queue->space);
        free(queue->items);
        free(queue);
    }
}

SemaphoreHandle_t xSemaphoreCreateBinary(void)
{
    SemaphoreHandle_t semaphore = calloc(1u, sizeof(*semaphore));
    if(semaphore != NULL) {
        (void)pthread_mutex_init(&semaphore->lock, NULL);
        (void)pthread_cond_init(&semaphore->signal, NULL);
    }
    return semaphore;
}

int xSemaphoreGive(SemaphoreHandle_t semaphore)
{
    (void)pthread_mutex_lock(&semaphore->lock);
    semaphore->ready = true;
    (void)pthread_cond_signal(&semaphore->signal);
    (void)pthread_mutex_unlock(&semaphore->lock);
    return pdTRUE;
}

int xSemaphoreTake(SemaphoreHandle_t semaphore, uint32_t ticks)
{
    (void)pthread_mutex_lock(&semaphore->lock);
    const struct timespec until = deadline(ticks);
    while(!semaphore->ready) {
        if(ticks == 0u || (ticks != portMAX_DELAY &&
            pthread_cond_timedwait(&semaphore->signal, &semaphore->lock,
                &until) != 0)) {
            (void)pthread_mutex_unlock(&semaphore->lock);
            return pdFALSE;
        }
        if(ticks == portMAX_DELAY) {
            (void)pthread_cond_wait(&semaphore->signal, &semaphore->lock);
        }
    }
    semaphore->ready = false;
    (void)pthread_mutex_unlock(&semaphore->lock);
    return pdTRUE;
}

void vSemaphoreDelete(SemaphoreHandle_t semaphore)
{
    (void)pthread_mutex_destroy(&semaphore->lock);
    (void)pthread_cond_destroy(&semaphore->signal);
    free(semaphore);
}

/// @brief A detached test thread owns the task payload after creation.
typedef struct {
    void (*entry)(void *);
    void *argument;
} kct_mock_task_start;

static void *thread_start(void *argument)
{
    kct_mock_task_start *start = argument;
    void (*entry)(void *) = start->entry;
    void *task_argument = start->argument;
    free(start);
    entry(task_argument);
    return NULL;
}

int xTaskCreate(void (*function)(void *), const char *name,
    uint32_t stack_depth, void *parameter, unsigned int priority,
    TaskHandle_t *handle)
{
    (void)name;
    (void)stack_depth;
    (void)priority;
    if(fail_next_task) {
        fail_next_task = false;
        return pdFALSE;
    }
    kct_mock_task_start *start = malloc(sizeof(*start));
    if(start == NULL) {
        return pdFALSE;
    }
    start->entry = function;
    start->argument = parameter;
    pthread_t thread;
    if(pthread_create(&thread, NULL, thread_start, start) != 0) {
        free(start);
        return pdFALSE;
    }
    (void)pthread_detach(thread);
    if(handle != NULL) {
        static struct kct_mock_task_handle task;
        *handle = &task;
    }
    return pdPASS;
}

int xTaskCreatePinnedToCore(void (*function)(void *), const char *name,
    uint32_t stack_depth, void *parameter, unsigned int priority,
    TaskHandle_t *handle, int core)
{
    if(core != tskNO_AFFINITY && (core < 0 || core >= configNUMBER_OF_CORES)) {
        return pdFALSE;
    }
    last_task_core = core;
    return xTaskCreate(function, name, stack_depth, parameter, priority, handle);
}

void vTaskDelete(TaskHandle_t handle)
{
    (void)handle;
    pthread_exit(NULL);
}

// End of file.
