///
/// @file test_task_configuration.c
///
/// @brief Verify worker core selection and the single-element motion mailbox.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

#include "kct_task_configuration.h"
#include "freertos/queue.h"

int main(int argc, char **argv)
{
    assert(argc == 4);
    assert(KCT_LVGL_FLUSH_TASK_CORE == atoi(argv[1]));
    assert(KCT_AUDIO_WRITER_TASK_CORE == atoi(argv[2]));
    assert(KCT_MOTION_WORKER_TASK_CORE == atoi(argv[3]));
    assert(kct_task_configuration_resolve_core(-1) == tskNO_AFFINITY);
    assert(kct_task_configuration_resolve_core(0) == 0);
    assert(kct_task_configuration_resolve_core(1) ==
        (configNUMBER_OF_CORES == 2 ? 1 : tskNO_AFFINITY));
    assert(kct_task_configuration_resolve_core(2) == tskNO_AFFINITY);

    QueueHandle_t mailbox = xQueueCreate(1u, sizeof(int));
    assert(mailbox != NULL);
    int old = 10;
    int latest = 20;
    int received = 0;
    assert(xQueueOverwrite(mailbox, &old) == pdTRUE);
    assert(xQueueOverwrite(mailbox, &latest) == pdTRUE);
    assert(xQueueReceive(mailbox, &received, 0u) == pdTRUE);
    assert(received == latest);
    assert(xQueueReceive(mailbox, &received, 0u) == pdFALSE);
    vQueueDelete(mailbox);
    puts("PASS: task affinity configuration and latest-snapshot mailbox");
    return 0;
}

// End of file.
