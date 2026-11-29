///
/// @file main.c
///
/// @brief USB storage flash-drive hello.txt write and read example.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <stdbool.h>
#include <stdio.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "kct_storage_controllers_usb.h"

/// @brief Start USB detection and use the first FAT USB flash drive.
void app_main(void)
{
    // No USB callbacks, bus assignments or mount calls are needed here.
    // The USB host hardware must supply the correct VBUS power externally.
    kct_storage_controllers_usb storage = {0};

    esp_err_t result = kct_storage_controllers_usb_initialize(&storage);

    if(result != ESP_OK) {
        printf("USB initialisation failed: %s\n", esp_err_to_name(result));
        return;
    }

    printf("Insert a FAT-formatted USB flash drive.\n");

    // Demonstrate write/read once for every newly mounted USB drive.
    bool tested_current_drive = false;
    bool reported_mount_error = false;

    while(true) {
        kct_storage_controllers_usb_status status =
            kct_storage_controllers_usb_get_status(&storage);

        if(status == KCT_STORAGE_CONTROLLERS_USB_MOUNTED) {
            reported_mount_error = false;
            if(!tested_current_drive) {
                char contents[96] = {0};

                result = kct_storage_controllers_usb_set(&storage,
                    "hello.txt", "Hello from KCT USB storage!\n");

                if(result == ESP_OK) {
                    result = kct_storage_controllers_usb_get(&storage,
                        "hello.txt", contents, sizeof(contents));
                }

                if(result == ESP_OK) {
                    printf("USB /usb/hello.txt: %s", contents);
                } else {
                    printf("USB read/write failed: %s\n",
                        esp_err_to_name(result));
                }

                tested_current_drive = true;
            }
        } else {
            // A later insertion can be tested after safe removal.
            tested_current_drive = false;

            if(status == KCT_STORAGE_CONTROLLERS_USB_ERROR &&
                !reported_mount_error) {
                printf("USB mount error: %s\n", esp_err_to_name(
                    kct_storage_controllers_usb_get_last_error(&storage)));
                reported_mount_error = true;
            } else if(status == KCT_STORAGE_CONTROLLERS_USB_WAITING) {
                reported_mount_error = false;
            }
        }

        // Your application code goes here.
        vTaskDelay(pdMS_TO_TICKS(1000u));
    }
}

// End of file.
