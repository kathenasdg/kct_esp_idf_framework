///
/// @file kct_touch_controllers_cst_reset.c
///
/// @brief Optional active-low reset helpers for CST816S and CST9220 I2C panels.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "driver/gpio.h"

#include "kct_touch_controllers.h"

/// @brief Perform a GPIO reset pulse using the known controller startup delay.
/// @note Board-specific GPIO assignment remains the caller's responsibility.
static esp_err_t kct_touch_controllers_cst_reset(gpio_num_t reset_gpio_number,
    uint32_t ready_delay_milliseconds)
{
    if(!GPIO_IS_VALID_OUTPUT_GPIO(reset_gpio_number)) {
        return ESP_ERR_INVALID_ARG;
    }

    const gpio_config_t configuration = {
        .pin_bit_mask = 1ULL << reset_gpio_number,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE
    };

    esp_err_t operation_result = gpio_config(&configuration);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    operation_result = gpio_set_level(reset_gpio_number, 0u);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    vTaskDelay(pdMS_TO_TICKS(10u));
    operation_result = gpio_set_level(reset_gpio_number, 1u);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    vTaskDelay(pdMS_TO_TICKS(ready_delay_milliseconds));

    return ESP_OK;
}

/// @brief Pulse CST816S RESET low for 10 ms and allow 50 ms to boot.
esp_err_t kct_touch_controllers_cst816s_prepare(gpio_num_t reset_gpio_number)
{
    return kct_touch_controllers_cst_reset(reset_gpio_number, 50u);
}

/// @brief Pulse CST9220 RESET low for 10 ms and allow 100 ms to boot.
esp_err_t kct_touch_controllers_cst9220_prepare(gpio_num_t reset_gpio_number)
{
    return kct_touch_controllers_cst_reset(reset_gpio_number, 100u);
}

// End of file.
