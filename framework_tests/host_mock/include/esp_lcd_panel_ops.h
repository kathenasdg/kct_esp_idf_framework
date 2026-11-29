///
/// @file esp_lcd_panel_ops.h
///
/// @brief Host RGB panel operation declarations for ST7701S drawing tests.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once
// The RGB panel handle and drawing entry points record commands, not pixels
// sent to a display connector.

#include "esp_lcd_panel_rgb.h"

/// @brief Initialize, draw to and release the in-memory ST7701S RGB panel.
/// @details Drawing assertions check bounds and RGB565 contents, while panel
/// allocation and deletion counters verify lifetime management.
esp_err_t esp_lcd_panel_init(esp_lcd_panel_handle_t panel);
esp_err_t esp_lcd_panel_del(esp_lcd_panel_handle_t panel);
esp_err_t esp_lcd_panel_draw_bitmap(esp_lcd_panel_handle_t panel,
    int x0, int y0, int x1, int y1, const uint16_t *pixels);

// End of file.
