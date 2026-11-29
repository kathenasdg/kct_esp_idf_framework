///
/// @file main.c
///
/// @brief Minimal YAML-configured controller-board application.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <stdbool.h>
#include <stdio.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "kct_mcu_controller_boards.h"

/// @brief Load the board selected by YAML and run application logic.
void app_main(void)
{
    kct_mcu_controller_boards board = {0};

    // Build-time YAML supplies the board identity, chip and GPIO mapping.
    esp_err_t result = kct_mcu_controller_boards_initialize(&board);

    if(result != ESP_OK) {
        printf("Board initialisation failed: %s\n", esp_err_to_name(result));
        return;
    }

    printf("Board profile: %s (%s)\n", board.device_name, board.device_id);

    // Compatibility validation is not proof of the physical board model.
    kct_mcu_controller_boards_hardware_report report = {0};

    if(kct_mcu_controller_boards_get_hardware_report(&board, &report) ==
        ESP_OK) {
        char description[256] = {0};

        if(kct_mcu_controller_boards_format_hardware_report(
                &report, description, sizeof(description)) == ESP_OK) {
            printf("%s\n", description);
        }
    }

    while(true) {
        // Your board-specific application code goes here.
        // GPIO mappings can be read with
        // kct_mcu_controller_boards_get_digital_gpio().
        vTaskDelay(pdMS_TO_TICKS(1000u));
    }
}

// End of file.
