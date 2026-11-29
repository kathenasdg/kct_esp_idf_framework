///
/// @file main.c
///
/// @brief Minimal YAML-configured touch-only application.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <stdbool.h>
#include <stdio.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "kct_touch_controllers.h"

/// @brief Initialise the selected touch controller and enter the application
/// loop.
void app_main(void)
{
    kct_touch_controllers_profile_device touch = {0};

    // The controller, I2C bus, address and reset pins come from the selected
    // YAML profile. No application-side bus registration is necessary.
    esp_err_t result = kct_touch_controllers_profile_initialize(&touch);

    if(result != ESP_OK) {
        printf("Touch initialisation failed: %s\n", esp_err_to_name(result));
        return;
    }

    while(true) {
        kct_touch_controllers_point points[5] = {0};
        size_t point_count = 0u;

        result = kct_touch_controllers_profile_get_points(
            &touch, points, 5u, &point_count);

        if(result == ESP_OK && point_count > 0u) {
            printf("Touch: x=%u y=%u\n", points[0].x_position,
                points[0].y_position);
        } else if(result != ESP_OK && result != ESP_ERR_NOT_FINISHED) {
            printf("Touch read failed: %s\n", esp_err_to_name(result));
        }

        // Your application code goes here.
        vTaskDelay(pdMS_TO_TICKS(100u));
    }

    // Call kct_touch_controllers_profile_deinitialize(&touch) when shutting
    // down.
}

// End of file.
