///
/// @file kct_display_controllers_rgb.c
///
/// @brief Shared RGB565 transport for ST7701S and ST7262 panels.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <string.h>

#include "esp_lcd_panel_rgb.h"
#include "esp_lcd_panel_ops.h"

#include "kct_display_controllers_rgb.h"
#include "kct_io_expanders_tca9554.h"

/// @brief Validate RGB timing, wiring, reserved pins and pin sharing.
bool kct_display_controllers_rgb_validate_configuration(const
    kct_display_controllers_configuration *configuration)
{
    if(configuration == NULL || (configuration->controller !=
        KCT_DISPLAY_CONTROLLERS_CONTROLLER_ST7701S &&
         configuration->controller !=
             KCT_DISPLAY_CONTROLLERS_CONTROLLER_ST7262) ||
        configuration->data_command_gpio_number != GPIO_NUM_NC ||
        (configuration->serial_control_expander != NULL &&
         (configuration->controller !=
            KCT_DISPLAY_CONTROLLERS_CONTROLLER_ST7701S ||
          !configuration->serial_control_expander->initialized)) ||
        configuration->rgb == NULL ||
        configuration->rgb->pixel_clock_hertz == 0u ||
        configuration->rgb->hsync_pulse_width == 0u ||
            configuration->rgb->vsync_pulse_width ==
            0u ||
        configuration->rgb->pixel_clock_hertz > 40000000u ||
        configuration->panel_width_pixels == 0u ||
            configuration->panel_height_pixels == 0u ||
        configuration->panel_width_pixels > 4096u ||
            configuration->panel_height_pixels > 4096u ||
        (configuration->backlight_gpio_configured &&
            configuration->backlight_active_level > 1u))
            return false;

    // Serial startup pins are used before scanout is started. Overlap
    // with RGB data pins is intentional on supported panel designs.
    const gpio_num_t serial_gpio_numbers[] =
        {configuration->chip_select_gpio_number,
                                   configuration->clock_gpio_number,
                        configuration->data_gpio_number};
    const gpio_num_t rgb_control_gpio_numbers[] =
        {configuration->rgb->pclk_gpio_number,
        configuration->rgb->hsync_gpio_number,
                                      configuration->rgb->vsync_gpio_number,
                        configuration->rgb->de_gpio_number};
    // RGB data and control pins must be unique. Serial pins may overlap RGB
    // pins:
    // the 9-bit configuration phase completes BEFORE the RGB peripheral starts.
    gpio_num_t rgb_gpio_numbers[20];
    memcpy(rgb_gpio_numbers, rgb_control_gpio_numbers,
        sizeof(rgb_control_gpio_numbers));
    memcpy(rgb_gpio_numbers + 4, configuration->rgb->data_gpio_numbers,
           sizeof(configuration->rgb->data_gpio_numbers));

    for(size_t pin_index = 0u; pin_index < 3u; pin_index++) {
        const gpio_num_t maximum_pin =
            configuration->serial_control_expander == NULL ?
            GPIO_NUM_MAX : 8;
        if(serial_gpio_numbers[pin_index] < 0 ||
            serial_gpio_numbers[pin_index] >= maximum_pin) return false;
        for(size_t other_pin_index =
            pin_index + 1u; other_pin_index < 3u; other_pin_index++)
            if(serial_gpio_numbers[pin_index] ==
                serial_gpio_numbers[other_pin_index]) return false;
    }

    for(size_t pin_index = 0u; pin_index < 20u; pin_index++) {
        // DE is optional for ST7701S panels using RGB sync mode.
        if(pin_index == 3u &&
            rgb_gpio_numbers[pin_index] == GPIO_NUM_NC) continue;
        if(rgb_gpio_numbers[pin_index] < 0 ||
            rgb_gpio_numbers[pin_index] >= GPIO_NUM_MAX) return false;
        for(size_t other_pin_index =
            pin_index + 1u; other_pin_index < 20u; other_pin_index++)
            if(rgb_gpio_numbers[pin_index] ==
                rgb_gpio_numbers[other_pin_index]) return false;
    }

    const gpio_num_t reserved_gpio_numbers[] =
        {configuration->reset_gpio_number,
        configuration->backlight_gpio_configured ?
            configuration->backlight_gpio_number :
            GPIO_NUM_NC};

    for(size_t pin_index = 0u; pin_index < 2u; pin_index++) {
        if(reserved_gpio_numbers[pin_index] == GPIO_NUM_NC) {
            continue;
        }

        if(reserved_gpio_numbers[pin_index] < 0 ||
            reserved_gpio_numbers[pin_index] >= GPIO_NUM_MAX) {
            return false;
        }

        if(pin_index == 1u &&
            reserved_gpio_numbers[0] == reserved_gpio_numbers[1]) {
            return false;
        }

        for(size_t other_pin_index =
            0u; other_pin_index < 20u; other_pin_index++) {
            if(reserved_gpio_numbers[pin_index] ==
                rgb_gpio_numbers[other_pin_index]) {
                return false;
            }
        }

        for(size_t other_pin_index =
            0u; other_pin_index < 3u; other_pin_index++) {
            // Expander line numbers are not ESP32 GPIO numbers.
            if(configuration->serial_control_expander == NULL &&
                reserved_gpio_numbers[pin_index] ==
                    serial_gpio_numbers[other_pin_index]) {
                return false;
            }
        }
    }

    return true;
}

/// @brief Prepare serial control pins before starting RGB scanout.
esp_err_t kct_display_controllers_rgb_initialize(kct_display_controllers
    *display)
{
    const kct_display_controllers_configuration *configuration =
        &display->configuration;
    const gpio_num_t gpio_numbers[] = {configuration->chip_select_gpio_number,
        configuration->clock_gpio_number, configuration->data_gpio_number};

    esp_err_t operation_result = ESP_OK;
    if(configuration->serial_control_expander != NULL) {
        // Set inactive levels before enabling outputs to avoid stray clocks.
        kct_io_expanders_tca9554 *expander =
            configuration->serial_control_expander;
        for(size_t pin_index = 0u; pin_index < 3u; pin_index++) {
            const bool high = pin_index == 0u ||
                (pin_index == 1u &&
                 !configuration->st7701s_spi_falling_edge);
            operation_result = kct_io_expanders_tca9554_set_level(
                expander, (uint8_t)gpio_numbers[pin_index], high);
            if(operation_result != ESP_OK) {
                return operation_result;
            }
        }
        for(size_t pin_index = 0u; pin_index < 3u; pin_index++) {
            operation_result = kct_io_expanders_tca9554_set_output(
                expander, (uint8_t)gpio_numbers[pin_index]);
            if(operation_result != ESP_OK) {
                return operation_result;
            }
        }
    } else {
        // Direct ESP GPIOs remain available to non-Waveshare ST7701S boards.
        for(size_t pin_index = 0u; pin_index < 3u; pin_index++) {
            operation_result = gpio_set_direction(gpio_numbers[pin_index],
                GPIO_MODE_OUTPUT);
            if(operation_result != ESP_OK) {
                return operation_result;
            }
        }
        operation_result = gpio_set_level(
            configuration->chip_select_gpio_number, 1u);
        if(operation_result == ESP_OK) {
            operation_result = gpio_set_level(
                configuration->clock_gpio_number,
                configuration->st7701s_spi_falling_edge ? 0u : 1u);
        }

        if(operation_result == ESP_OK) {
            operation_result = gpio_set_level(
                configuration->data_gpio_number, 0u);
        }

        if(operation_result != ESP_OK) {
            return operation_result;
        }
    }

    if(configuration->reset_gpio_number != GPIO_NUM_NC) {
        operation_result = gpio_set_direction(configuration->reset_gpio_number,
            GPIO_MODE_OUTPUT);
        if(operation_result != ESP_OK) {
            return operation_result;
        }

        operation_result = gpio_set_level(configuration->reset_gpio_number, 1u);
        if(operation_result != ESP_OK) {
            return operation_result;
        }
    }

    if(configuration->backlight_gpio_configured) {
        operation_result =
            gpio_set_direction(configuration->backlight_gpio_number,
            GPIO_MODE_OUTPUT);
        if(operation_result != ESP_OK) {
            return operation_result;
        }

        operation_result = gpio_set_level(configuration->backlight_gpio_number,
            1u - configuration->backlight_active_level);
        if(operation_result != ESP_OK) {
            return operation_result;
        }
    }

    return ESP_OK;
}

/// @brief Create and initialise the RGB panel with the supplied pixel timing.
esp_err_t kct_display_controllers_rgb_start(kct_display_controllers
    *display)
{
    // The copied RGB timing description is valid until this setup ends.
    // The panel driver owns its timing and signal configuration afterwards.
    const kct_display_controllers_configuration *configuration =
        &display->configuration;
    esp_lcd_rgb_panel_config_t panel_configuration = {
        .clk_src = LCD_CLK_SRC_DEFAULT,
        .data_width = 16,
        .num_fbs = 1,
        // ESP-IDF 6.1 uses explicit pixel formats, not bits_per_pixel.
        .in_color_format = LCD_COLOR_FMT_RGB565,
        .out_color_format = LCD_COLOR_FMT_RGB565,
        .disp_gpio_num = -1,
        .pclk_gpio_num = configuration->rgb->pclk_gpio_number,
        .hsync_gpio_num = configuration->rgb->hsync_gpio_number,
        .vsync_gpio_num = configuration->rgb->vsync_gpio_number,
        .de_gpio_num = configuration->rgb->de_gpio_number,
        .timings = {
            .pclk_hz = configuration->rgb->pixel_clock_hertz,
            .h_res = configuration->panel_width_pixels,
            .v_res = configuration->panel_height_pixels,
            .hsync_pulse_width = configuration->rgb->hsync_pulse_width,
            .hsync_back_porch = configuration->rgb->hsync_back_porch,
            .hsync_front_porch = configuration->rgb->hsync_front_porch,
            .vsync_pulse_width = configuration->rgb->vsync_pulse_width,
            .vsync_back_porch = configuration->rgb->vsync_back_porch,
            .vsync_front_porch = configuration->rgb->vsync_front_porch,
        },
        .flags.fb_in_psram = configuration->rgb->framebuffer_in_psram,
    };

    for(size_t pin_index = 0u; pin_index < 16u; pin_index++) {
        panel_configuration.data_gpio_nums[pin_index] =
            configuration->rgb->data_gpio_numbers[pin_index];
    }

    esp_lcd_panel_handle_t panel_handle = NULL;
    esp_err_t operation_result = esp_lcd_new_rgb_panel(&panel_configuration,
        &panel_handle);
    if(operation_result != ESP_OK) {
        return operation_result;
    }
    display->rgb_panel = panel_handle;

    operation_result = esp_lcd_panel_init(panel_handle);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    // The driver owns a single framebuffer. Never allocate a staging buffer
    // if the framebuffer cannot be obtained.
    void *framebuffer = NULL;
    operation_result = esp_lcd_rgb_panel_get_frame_buffer(panel_handle, 1u,
        &framebuffer);
    if(operation_result != ESP_OK) return operation_result;
    if(framebuffer == NULL || (uintptr_t)framebuffer % sizeof(uint16_t) != 0u) {
        return ESP_ERR_INVALID_STATE;
    }
    display->rgb_framebuffer = framebuffer;

    // Cover the full framebuffer while the backlight is held off.
    return kct_display_controllers_rgb_fill_rectangle(display, 0u, 0u,
        (configuration->panel_width_pixels - 1u),
        (configuration->panel_height_pixels - 1u), 0x0000u);
}

/// @brief Write one native RGB565 pixel directly into the framebuffer.
esp_err_t kct_display_controllers_rgb_write_pixel(kct_display_controllers
    *display,
                                            uint16_t pixel_x, uint16_t pixel_y,
                        uint16_t pixel_colour)
{
    if(display->rgb_panel == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    if(pixel_x >= display->active_width_pixels ||
        pixel_y >= display->active_height_pixels)
        {
        return ESP_ERR_INVALID_ARG;
    }

    if(display->rgb_framebuffer == NULL) return ESP_ERR_INVALID_STATE;
    display->rgb_framebuffer[(size_t)pixel_y * display->active_width_pixels +
        pixel_x] = pixel_colour;
    return esp_lcd_panel_draw_bitmap(display->rgb_panel, pixel_x, pixel_y,
        pixel_x + 1, pixel_y + 1, display->rgb_framebuffer);
}

/// @brief Fill a rectangle directly in the driver-owned RGB framebuffer.
esp_err_t kct_display_controllers_rgb_fill_rectangle(
        kct_display_controllers *display,
                                    uint16_t start_x, uint16_t start_y,
                                    uint16_t end_x, uint16_t end_y,
                                        uint16_t pixel_colour)
{
    if(display->rgb_panel == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    if(start_x > end_x || start_y > end_y ||
        end_x >= display->active_width_pixels ||
        end_y >= display->active_height_pixels) {
            return ESP_ERR_INVALID_ARG;
    }

    if(display->rgb_framebuffer == NULL) return ESP_ERR_INVALID_STATE;
    const size_t stride = display->active_width_pixels;
    const size_t width = (size_t)end_x - start_x + 1u;
    uint16_t *first = display->rgb_framebuffer + (size_t)start_y * stride +
        start_x;
    if(pixel_colour == 0u && width == stride) {
        memset(first, 0, width * ((size_t)end_y - start_y + 1u) *
            sizeof(uint16_t));
    } else {
        for(size_t x = 0u; x < width; x++) first[x] = pixel_colour;
        for(size_t y = (size_t)start_y + 1u; y <= end_y; y++) {
            memcpy(display->rgb_framebuffer + y * stride + start_x, first,
                width * sizeof(uint16_t));
        }
    }
    // A pointer within driver-owned framebuffer memory selects the native
    // no-copy cache writeback path. End coordinates are exclusive.
    return esp_lcd_panel_draw_bitmap(display->rgb_panel, start_x, start_y,
        (int)end_x + 1, (int)end_y + 1, display->rgb_framebuffer);
}

/// @brief Turn off the panel, release RGB scanout, and reset serial pins.
/// @note Retain the first error while attempting all safe GPIO cleanup.
esp_err_t kct_display_controllers_rgb_deinitialize(
    kct_display_controllers *display)
{
    esp_err_t first_error = ESP_OK;

    if(display->configuration.backlight_gpio_configured) {
        esp_err_t operation_result = gpio_set_level(
            display->configuration.backlight_gpio_number,
            1u - display->configuration.backlight_active_level);
        if(operation_result != ESP_OK) {
            first_error = operation_result;
        }
    }

    if(display->rgb_panel != NULL) {
        esp_err_t operation_result = esp_lcd_panel_del(display->rgb_panel);
        if(operation_result != ESP_OK) {
            return first_error == ESP_OK ? operation_result : first_error;
        }
        display->rgb_panel = NULL;
        display->rgb_framebuffer = NULL;
    }

    const gpio_num_t owned_gpio_numbers[] = {
        display->configuration.chip_select_gpio_number,
        display->configuration.clock_gpio_number,
        display->configuration.data_gpio_number,
        display->configuration.reset_gpio_number
    };

    for(size_t pin_index = 0u; pin_index <
        sizeof(owned_gpio_numbers) / sizeof(owned_gpio_numbers[0]);
        pin_index++) {
        // Expander pins remain borrowed, and must not be reset as MCU GPIOs.
        if(display->configuration.serial_control_expander != NULL &&
            pin_index < 3u) {
            continue;
        }

        if(owned_gpio_numbers[pin_index] == GPIO_NUM_NC) {
            continue;
        }

        esp_err_t operation_result = gpio_reset_pin(
            owned_gpio_numbers[pin_index]);
        if(operation_result != ESP_OK && first_error == ESP_OK) {
            first_error = operation_result;
        }
    }

    return first_error;
}


// End of file.
