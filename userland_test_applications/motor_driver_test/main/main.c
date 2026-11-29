///
/// @file main.c
///
/// @brief Minimal safety-first motor driver application using explicit GPIO
/// assignments.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <stdbool.h>
#include <stdio.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "kct_motor_driver.h"

/// @brief Change these pins only after checking the driver and board wiring.
static const bool initialise_motor_hardware = false;

static const gpio_num_t motor_step_gpio = GPIO_NUM_NC;
static const gpio_num_t motor_direction_gpio = GPIO_NUM_NC;
static const gpio_num_t motor_enable_gpio = GPIO_NUM_NC;

/// @brief Configure a safe, stationary STEP/DIR driver and run the application.
void app_main(void)
{
    // The current YAML schema does not describe a connected motor driver.
    // No GPIO can safely be inferred from the ESP32 board profile alone.
    if(!initialise_motor_hardware) {
        printf("Motor hardware disabled; configure verified pins before "
            "enabling it.\n");
        return;
    }

    kct_motor_driver_configuration configuration = {0};

    esp_err_t result = kct_motor_driver_get_default_configuration(
        KCT_MOTOR_DRIVER_DRV8825, &configuration);

    if(result != ESP_OK) {
        printf("Motor configuration failed: %s\n", esp_err_to_name(result));
        return;
    }

    configuration.step_gpio_number = motor_step_gpio;
    configuration.direction_gpio_number = motor_direction_gpio;
    configuration.enable_gpio_number = motor_enable_gpio;

    kct_motor_driver motor = {0};

    result = kct_motor_driver_initialize(&motor, &configuration);

    if(result != ESP_OK) {
        printf("Motor initialisation failed: %s\n", esp_err_to_name(result));
        return;
    }

    // Remain disabled: no step pulse or non-zero speed command is issued.
    result = kct_motor_driver_set_enabled(&motor, false);

    if(result != ESP_OK) {
        printf("Unable to disable motor outputs: %s\n",
            esp_err_to_name(result));
        kct_motor_driver_deinitialize(&motor);
        return;
    }

    while(true) {
        // Your application code goes here, after adding external safety
        // controls.
        vTaskDelay(pdMS_TO_TICKS(1000u));
    }

    // Call kct_motor_driver_deinitialize(&motor) during controlled shutdown.
}

// End of file.
