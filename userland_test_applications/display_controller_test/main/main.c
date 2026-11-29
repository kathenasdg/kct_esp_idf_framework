///
/// @file main.c
///
/// @brief Minimal YAML-configured display-only application.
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

#include "kct_display_controllers.h"

/// @brief Initialise the YAML-selected display and enter the application loop.
void app_main(void)
{
    kct_display_controllers display = {0};

    // Controller, GPIOs, panel geometry and backlight come from the YAML
    // profile.
    esp_err_t result =
        kct_display_controllers_initialize_from_build_profile(&display);

    if(result != ESP_OK) {
        printf("Display initialisation failed: %s\n", esp_err_to_name(result));
        return;
    }

    uint16_t width = 0u;
    uint16_t height = 0u;

    result = kct_display_controllers_get_dimensions(&display, &width, &height);

    // Three horizontal RGB565 bands cover the full logical display area.
    // Calculate boundaries from the actual dimensions so rotation and panels
    // with heights not divisible by three still receive complete coverage.
    if(result == ESP_OK && (width == 0u || height < 3u)) {
        result = ESP_ERR_INVALID_SIZE;
    }

    if(result == ESP_OK) {
        const uint16_t band_colours[3] = {0xF800u, 0x07E0u, 0x001Fu};

        for(uint32_t band = 0u; band < 3u && result == ESP_OK; band++) {
            uint16_t first_row = (uint16_t)((uint32_t)height * band / 3u);
            uint16_t last_row = (uint16_t)(
                (uint32_t)height * (band + 1u) / 3u - 1u);

            result = kct_display_controllers_fill_rectangle(
                &display, 0u, first_row, width - 1u, last_row,
                band_colours[band]);
        }
    }

    if(result != ESP_OK) {
        printf("Display drawing failed: %s\n", esp_err_to_name(result));
        kct_display_controllers_deinitialize(&display);
        return;
    }

    while(true) {
        // Your application code goes here.
        vTaskDelay(pdMS_TO_TICKS(1000u));
    }
}

// End of file.
