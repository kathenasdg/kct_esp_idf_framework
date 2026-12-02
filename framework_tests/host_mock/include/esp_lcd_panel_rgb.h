///
/// @file esp_lcd_panel_rgb.h
///
/// @brief Host ESP-IDF 6.1 RGB panel type definitions for ST7701S regressions.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once
// Only RGB timing and pixel-format fields read by the regression suite are
// modelled here.

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"
#include "driver/gpio.h"

/// @brief RGB clock defaults and maximum data bus width used by the mock.
enum {
    LCD_CLK_SRC_DEFAULT = 0,
    ESP_LCD_RGB_BUS_WIDTH_MAX = 24
};

/// @brief The LCD handle points to a single in-memory panel fixture.
struct mock_lcd_panel;
typedef struct mock_lcd_panel *esp_lcd_panel_handle_t;

/// @brief Pixel clock, resolution and horizontal/vertical porch timing.
/// @details These are checked against the requested configuration, but the
/// mock does not generate real LCD clock or synchronization signals.
typedef struct {
    uint32_t pclk_hz;
    unsigned h_res, v_res;
    unsigned hsync_pulse_width, hsync_back_porch, hsync_front_porch;
    unsigned vsync_pulse_width, vsync_back_porch, vsync_front_porch;
} esp_lcd_rgb_timing_t;

/// @brief Match ESP-IDF 6.1 RGB input/output colour format fields.
// Mirror ESP-IDF 6.1's explicit RGB pixel format fields.
typedef enum {
    LCD_COLOR_FMT_RGB565 = 0x01,
    LCD_COLOR_FMT_RGB888 = 0x02
} lcd_color_format_t;

typedef struct {
    int clk_src;
    unsigned data_width;
    unsigned num_fbs;
    lcd_color_format_t in_color_format;
    lcd_color_format_t out_color_format;
    int disp_gpio_num, pclk_gpio_num, hsync_gpio_num, vsync_gpio_num,
        de_gpio_num;
    gpio_num_t data_gpio_nums[ESP_LCD_RGB_BUS_WIDTH_MAX];
    esp_lcd_rgb_timing_t timings;
    struct { unsigned fb_in_psram:1; } flags;
} esp_lcd_rgb_panel_config_t;

/// @brief Record RGB565 bus pins, timing and PSRAM framebuffer preference.
esp_err_t esp_lcd_new_rgb_panel(const esp_lcd_rgb_panel_config_t *cfg,
    esp_lcd_panel_handle_t *panel);

/// @brief Borrow the mock driver's native framebuffer without copying.
esp_err_t esp_lcd_rgb_panel_get_frame_buffer(esp_lcd_panel_handle_t panel,
    uint32_t fb_num, void **fb0, ...);

// End of file.
