///
/// @file kct_touch_controllers_ft6336u_reset.c
///
/// @brief Active-low FT6336U reset before I2C probing.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "driver/gpio.h"

#include "kct_touch_controllers.h"

esp_err_t kct_touch_controllers_ft6336u_prepare(gpio_num_t reset_gpio_number)
{
    if(!GPIO_IS_VALID_OUTPUT_GPIO(reset_gpio_number)) {
        return ESP_ERR_INVALID_ARG;
    }

    const gpio_config_t output_configuration = {
        .pin_bit_mask = (1ULL << reset_gpio_number),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };

    esp_err_t result = gpio_config(&output_configuration);
    if(result != ESP_OK) {
        return result;
    }

    const gpio_num_t rst = reset_gpio_number;
    result = gpio_set_level(rst, 0u);
    if(result != ESP_OK) {
        return result;
    }

    vTaskDelay(pdMS_TO_TICKS(10u));

    result = gpio_set_level(rst, 1u);
    if(result != ESP_OK) {
        return result;
    }

    vTaskDelay(pdMS_TO_TICKS(500u));

    return ESP_OK;
}

// End of file.
