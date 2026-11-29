///
/// @file main.c
///
/// @brief Minimal safety-first CNC shield application using verified axis
/// GPIOs.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <stdbool.h>
#include <stdio.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "kct_cnc_shield.h"

/// @brief Assign these only after verifying shield wiring and motor safety.
static const bool initialise_cnc_hardware = false;

static const gpio_num_t shared_enable_gpio = GPIO_NUM_NC;
static const gpio_num_t x_step_gpio = GPIO_NUM_NC;
static const gpio_num_t x_direction_gpio = GPIO_NUM_NC;

/// @brief Initialise a safely disabled CNC shield and enter the application
/// loop.
void app_main(void)
{
    // Motor and CNC wiring is not part of the current device YAML schema.
    // It must be specified explicitly rather than guessed from the board name.
    if(!initialise_cnc_hardware) {
        printf("CNC hardware disabled; configure verified pins before "
            "enabling it.\n");
        return;
    }

    kct_cnc_shield_configuration configuration = {0};

    esp_err_t result = kct_cnc_shield_get_default_configuration(
        KCT_CNC_SHIELD_CNC_V3, KCT_MOTOR_DRIVER_A4988, &configuration);

    if(result != ESP_OK) {
        printf("CNC configuration failed: %s\n", esp_err_to_name(result));
        return;
    }

    configuration.shared_enable_gpio_number = shared_enable_gpio;
    configuration.x_axis.axis_enabled = true;
    configuration.x_axis.step_gpio_number = x_step_gpio;
    configuration.x_axis.direction_gpio_number = x_direction_gpio;

    kct_cnc_shield shield = {0};

    result = kct_cnc_shield_initialize(&shield, &configuration);

    if(result != ESP_OK) {
        printf("CNC initialisation failed: %s\n", esp_err_to_name(result));
        return;
    }

    // Keep every driver inactive until the application has safety interlocks.
    result = kct_cnc_shield_set_motors_enabled(&shield, false);

    if(result != ESP_OK) {
        printf("Unable to disable CNC drivers: %s\n", esp_err_to_name(result));
        kct_cnc_shield_deinitialize(&shield);
        return;
    }

    while(true) {
        // Your application code goes here. No step pulses are issued by
        // default.
        vTaskDelay(pdMS_TO_TICKS(1000u));
    }

    // Call kct_cnc_shield_deinitialize(&shield) during controlled shutdown.
}

// End of file.
