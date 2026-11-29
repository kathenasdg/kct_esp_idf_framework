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
#include "kct_display_controllers_rgb.h"
#include "kct_io_expanders_tca9554.h"
#include "kct_esp_microcontrollers.h"
#include "esp_heap_caps.h"
#if __has_include("soc/soc_caps.h")
#include "soc/soc_caps.h"
#endif
#if !__has_include("soc/soc_caps.h") || SOC_LCD_RGB_SUPPORTED
#include "esp_lcd_panel_rgb.h"
#include "esp_lcd_panel_ops.h"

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

    // Cover the full framebuffer while the backlight is held off.
    return kct_display_controllers_rgb_fill_rectangle(display, 0u, 0u,
        (configuration->panel_width_pixels - 1u),
        (configuration->panel_height_pixels - 1u), 0x0000u);
}

/// @brief Copy one native RGB565 pixel to the RGB panel framebuffer.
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

    // RGB scanout framebuffer is native 16-bit RGB565, not big-endian QSPI
    // bytes.
    return esp_lcd_panel_draw_bitmap(display->rgb_panel, pixel_x, pixel_y,
        pixel_x + 1, pixel_y + 1,
        &pixel_colour);
}

/// @brief Fill a rectangle through bounded temporary framebuffer tiles.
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

    // One bounded temporary allocation supplies tiles of any panel size.
    // Reduce tile size under memory pressure, but do not start drawing if
    // there is insufficient memory for even one RGB565 pixel.
    enum {
        KCT_RGB_FILL_BUFFER_BYTES = 1024,
        KCT_RGB565_BYTES_PER_PIXEL = sizeof(uint16_t),
        KCT_RGB_FREE_RESERVE_BYTES = 2048
    };

    const size_t rectangle_width = end_x - start_x + 1u;
    const size_t rectangle_height = end_y - start_y + 1u;
    const uint32_t capabilities = MALLOC_CAP_8BIT;
    size_t preferred_bytes = KCT_RGB_FILL_BUFFER_BYTES;
    const size_t maximum_pixels =
        KCT_RGB_FILL_BUFFER_BYTES / KCT_RGB565_BYTES_PER_PIXEL;
    // Tiny rectangles should allocate only the pixels they actually draw.
    // Divide first to avoid overflow when both dimensions are very large.
    if(rectangle_width <= maximum_pixels &&
        rectangle_height <= maximum_pixels / rectangle_width) {
        preferred_bytes = rectangle_width * rectangle_height *
            KCT_RGB565_BYTES_PER_PIXEL;
    }
    const kct_esp_microcontrollers_adaptive_buffer_request allocation_request =
        {
        .preferred_bytes = preferred_bytes,
        .minimum_bytes = KCT_RGB565_BYTES_PER_PIXEL,
        .alignment_bytes = KCT_RGB565_BYTES_PER_PIXEL,
        .free_reserve_bytes = KCT_RGB_FREE_RESERVE_BYTES
    };
    size_t buffer_bytes = 0u;
    esp_err_t operation_result =
        kct_esp_microcontrollers_choose_adaptive_buffer_size(
            heap_caps_get_free_size(capabilities),
            heap_caps_get_largest_free_block(capabilities),
            &allocation_request, &buffer_bytes);
    if(operation_result != ESP_OK) {
        return operation_result;
    }

    // The allocator may require metadata or another task may allocate
    // memory between the heap query and this attempt. Smaller tiles work.
    uint16_t *pixel_buffer = NULL;
    while(buffer_bytes >= KCT_RGB565_BYTES_PER_PIXEL) {
        pixel_buffer = (uint16_t *)heap_caps_malloc(buffer_bytes, capabilities);
        if(pixel_buffer != NULL) {
            break;
        }
        buffer_bytes /= 2u;
        buffer_bytes -= buffer_bytes % KCT_RGB565_BYTES_PER_PIXEL;
    }
    if(pixel_buffer == NULL) {
        return ESP_ERR_NO_MEM;
    }

    const size_t maximum_tile_width =
        buffer_bytes / KCT_RGB565_BYTES_PER_PIXEL;
    const size_t tile_width = rectangle_width < maximum_tile_width ?
        rectangle_width : maximum_tile_width;
    size_t tile_lines = buffer_bytes /
        (tile_width * KCT_RGB565_BYTES_PER_PIXEL);
    if(tile_lines > rectangle_height) {
        tile_lines = rectangle_height;
    }

    const size_t buffer_pixels = tile_width * tile_lines;
    for(size_t pin_index = 0u; pin_index < buffer_pixels; pin_index++) {
        pixel_buffer[pin_index] = pixel_colour;
    }

    // The RGB panel driver copies these pixels into its framebuffer before the
    // call returns, so the same small pixel_buffer can be reused for every
    // tile.
    operation_result = ESP_OK;

    for(uint32_t pixel_y = start_y; pixel_y <= end_y &&
        operation_result == ESP_OK; pixel_y += tile_lines) {
        size_t remaining_lines = end_y - pixel_y + 1u;
        const size_t draw_lines = remaining_lines < tile_lines ?
            remaining_lines : tile_lines;

        for(uint32_t pixel_x = start_x; pixel_x <= end_x &&
            operation_result == ESP_OK; pixel_x += tile_width) {
            size_t remaining_width = end_x - pixel_x + 1u;
            const size_t draw_width = remaining_width < tile_width ?
                remaining_width : tile_width;

            operation_result = esp_lcd_panel_draw_bitmap(display->rgb_panel,
                pixel_x, pixel_y, (pixel_x + draw_width),
                (pixel_y + draw_lines), pixel_buffer);
        }
    }

    heap_caps_free((uint8_t *)pixel_buffer);

    return operation_result;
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

#else

/// @brief Validate RGB timing, wiring, reserved pins and pin sharing.
bool kct_display_controllers_rgb_validate_configuration(
    const kct_display_controllers_configuration *configuration
        __attribute__((unused)))
{
    return false;
}

/// @brief Prepare serial control pins before starting RGB scanout.
esp_err_t kct_display_controllers_rgb_initialize(
    kct_display_controllers *display __attribute__((unused)))
{
    return ESP_ERR_NOT_SUPPORTED;
}

/// @brief Create and initialise the RGB panel with the supplied pixel timing.
esp_err_t kct_display_controllers_rgb_start(
    kct_display_controllers *display __attribute__((unused)))
{
    return ESP_ERR_NOT_SUPPORTED;
}

/// @brief Copy one native RGB565 pixel to the RGB panel framebuffer.
esp_err_t kct_display_controllers_rgb_write_pixel(
    kct_display_controllers *display __attribute__((unused)),
    uint16_t pixel_x __attribute__((unused)),
    uint16_t pixel_y __attribute__((unused)),
    uint16_t pixel_colour __attribute__((unused)))
{
    return ESP_ERR_NOT_SUPPORTED;
}

/// @brief Fill a rectangle through bounded temporary framebuffer tiles.
esp_err_t kct_display_controllers_rgb_fill_rectangle(
    kct_display_controllers *display __attribute__((unused)),
    uint16_t start_x __attribute__((unused)),
    uint16_t start_y __attribute__((unused)),
    uint16_t end_x __attribute__((unused)),
    uint16_t end_y __attribute__((unused)),
    uint16_t pixel_colour __attribute__((unused)))
{
    return ESP_ERR_NOT_SUPPORTED;
}

/// @brief Turn off the backlight and release RGB panel resources.
esp_err_t kct_display_controllers_rgb_deinitialize(
    kct_display_controllers *display __attribute__((unused)))
{
    return ESP_OK;
}

#endif

// End of file.
