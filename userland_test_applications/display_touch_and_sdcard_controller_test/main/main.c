///
/// @file main.c
///
/// @brief Minimal YAML-selected display, touch and SD-card example.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "kct_device_session.h"

/// @brief Initialise once; place application behaviour in the normal loop.
void app_main(void)
{
    // Display, touch, pins and optional SD-card wiring come from the YAML.
    kct_device_session device = {0};

    esp_err_t result = kct_device_session_initialize(&device, true);

    if(result != ESP_OK) {
        printf("Device initialisation failed: %s\n", esp_err_to_name(result));
        return;
    }

    // SD-card failure is optional; touch and display remain usable.
    if(kct_device_session_get_storage_ready(&device)) {
        char text[96] = {0};
        result = kct_storage_controllers_set(&device.storage, "hello.txt",
            "Hello from a KCT device!\n");

        if(result == ESP_OK) {
            result = kct_storage_controllers_get(&device.storage,
                "hello.txt", text, sizeof(text));
        }

        if(result == ESP_OK) {
            printf("SD card: %s", text);
        }
    } else {
        // Card problems are reported without stopping the display or touch.
        // This is a filesystem state, not a card-detect GPIO measurement.
        kct_device_session_error error = {0};
        kct_device_session_get_last_error(&device, &error);
        printf("SD card not available: %s\n",
            esp_err_to_name(error.result));
    }

    // Draw three horizontal RGB565 bands using the active display size.
    // The last band includes any remaining rows when height / 3 is uneven.
    uint16_t width = 0u;
    uint16_t height = 0u;
    result = kct_touch_display_controller_get_dimensions(
        &device.touch_display, &width, &height);

    if(result == ESP_OK && (width == 0u || height < 3u)) {
        result = ESP_ERR_INVALID_SIZE;
    }

    if(result == ESP_OK) {
        const uint16_t band_colours[3] = {0xF800u, 0x07E0u, 0x001Fu};

        for(uint32_t band = 0u; band < 3u && result == ESP_OK; band++) {
            uint16_t first_row = (uint16_t)((uint32_t)height * band / 3u);
            uint16_t last_row = (uint16_t)(
                (uint32_t)height * (band + 1u) / 3u - 1u);

            result = kct_touch_display_controller_fill_rectangle(
                &device.touch_display, 0u, first_row, width - 1u,
                last_row, band_colours[band]);
        }
    }

    if(result != ESP_OK) {
        printf("Display drawing failed: %s\n", esp_err_to_name(result));
        kct_device_session_deinitialize(&device);
        return;
    }

    while(true) {
        kct_touch_controllers_point points[5] = {0};
        size_t count = 0u;

        result = kct_device_session_get_touch_points(
            &device, points, 5u, &count);

        if(result == ESP_OK && count > 0u) {
            printf("Touch: x=%u y=%u\n", points[0].x_position,
                points[0].y_position);
        }

        vTaskDelay(pdMS_TO_TICKS(100u));
    }
}

// End of file.
