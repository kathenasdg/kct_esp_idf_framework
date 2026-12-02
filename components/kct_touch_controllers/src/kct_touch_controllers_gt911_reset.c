///
/// @file kct_touch_controllers_gt911_reset.c
///
/// @brief GT911 reset and I2C address selection using RESET and INT pins.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "driver/gpio.h"
#include "esp_rom_sys.h"

#include "kct_touch_controllers.h"

esp_err_t kct_touch_controllers_gt911_prepare(
    gpio_num_t reset_gpio_number,
    gpio_num_t interrupt_gpio_number,
    uint8_t i2c_address)
{
    if((i2c_address != 0x5Du && i2c_address != 0x14u) ||
        !GPIO_IS_VALID_OUTPUT_GPIO(reset_gpio_number) ||
        !GPIO_IS_VALID_OUTPUT_GPIO(interrupt_gpio_number) ||
        reset_gpio_number == interrupt_gpio_number) {
        return ESP_ERR_INVALID_ARG;
    }

    const gpio_config_t output_configuration = {
        .pin_bit_mask = (1ULL << reset_gpio_number) | (1ULL <<
            interrupt_gpio_number),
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

    const gpio_num_t intr = interrupt_gpio_number;
    result = gpio_set_level(intr, (i2c_address == 0x14u) ? 1u : 0u);
    if(result != ESP_OK) {
        gpio_set_level(rst, 1u);
        return result;
    }

    vTaskDelay(pdMS_TO_TICKS(10u));
    ///< GT911 address-select setup interval > 100 microseconds.
    esp_rom_delay_us(200u);

    result = gpio_set_level(rst, 1u);
    if(result != ESP_OK) {
        return result;
    }

    vTaskDelay(pdMS_TO_TICKS(10u)); ///< INT stable > 5 ms after RESET release.

    const gpio_config_t input_configuration = {
        .pin_bit_mask = (1ULL << interrupt_gpio_number),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };

    result = gpio_config(&input_configuration);
    if(result != ESP_OK) {
        return result;
    }

    /// @brief Allow GT911 firmware to become responsive.
    vTaskDelay(pdMS_TO_TICKS(50u));

    return ESP_OK;
}

// End of file.
