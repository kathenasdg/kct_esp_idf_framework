///
/// @file main.c
///
/// @brief Write and read hello.txt using the selected MCU-board YAML pins.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <stdbool.h>
#include <stdio.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "kct_storage_controllers.h"

/// @brief Initialise SD storage, verify file contents and run the main loop.
void app_main(void)
{
    // No SD-card GPIO numbers are required in application source code.
    kct_storage_controllers storage = {0};
    esp_err_t result = kct_storage_controllers_initialize(&storage);

    if(result != ESP_OK) {
        printf("SD card initialisation failed: %s\n",
            esp_err_to_name(result));
        return;
    }

    const char *message = "Hello from KCT SD-card storage!\n";
    char contents[96] = {0};

    result = kct_storage_controllers_set(&storage, "hello.txt", message);

    if(result == ESP_OK) {
        result = kct_storage_controllers_get(&storage, "hello.txt", contents,
            sizeof(contents));
    }

    if(result == ESP_OK) {
        printf("Read /sdcard/hello.txt: %s", contents);
    } else {
        printf("SD card read/write failed: %s\n",
            esp_err_to_name(result));
    }

    esp_err_t cleanup_result = kct_storage_controllers_deinitialize(&storage);

    if(cleanup_result != ESP_OK) {
        printf("SD card unmount failed: %s\n",
            esp_err_to_name(cleanup_result));
    }

    while(true) {
        // Your application code goes here.
        vTaskDelay(pdMS_TO_TICKS(1000u));
    }
}

// End of file.
