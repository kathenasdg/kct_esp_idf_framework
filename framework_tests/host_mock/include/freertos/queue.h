///
/// @file queue.h
///
/// @brief Queue declarations for threaded PCM buffering host tests.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once

#include <stddef.h>
#include <stdint.h>

#include "freertos/FreeRTOS.h"

/// @brief The implementation uses a pthread-backed bounded ring queue.
typedef struct kct_mock_queue *QueueHandle_t;

QueueHandle_t xQueueCreate(unsigned int count, unsigned int item_size);
int xQueueSend(QueueHandle_t queue, const void *item, TickType_t ticks);
int xQueueOverwrite(QueueHandle_t queue, const void *item);
int xQueueReceive(QueueHandle_t queue, void *item, TickType_t ticks);
void vQueueDelete(QueueHandle_t queue);

// End of file.
