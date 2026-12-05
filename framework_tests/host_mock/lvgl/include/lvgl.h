///
/// @file lvgl.h
///
/// @brief Small LVGL 9 host interface for KCT graphics regression tests.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once
// This deliberately partial LVGL v9 interface supports callback and buffer
// lifecycle tests only. It must not be treated as a renderer or copied into
// production.

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

typedef struct lv_display_t lv_display_t;
typedef struct lv_indev_t lv_indev_t;
typedef struct lv_obj_t lv_obj_t;
// LVGL 9 uses precise (potentially sub-pixel) line coordinates.
typedef struct {
    int32_t x;
    int32_t y;
} lv_point_precise_t;
typedef struct lv_event_t lv_event_t;
typedef uint32_t lv_color_t;

typedef struct {
    int32_t x1;
    int32_t y1;
    int32_t x2;
    int32_t y2;
} lv_area_t;

typedef struct {
    int32_t x;
    int32_t y;
} lv_point_t;

typedef struct {
    int state;
    lv_point_t point;
} lv_indev_data_t;

enum {
    LV_COLOR_FORMAT_RGB565 = 1,
    LV_DISPLAY_RENDER_MODE_PARTIAL = 1,
    LV_DISPLAY_RENDER_MODE_DIRECT = 2,
    LV_INDEV_TYPE_POINTER = 1,
    LV_INDEV_STATE_RELEASED = 0,
    LV_INDEV_STATE_PRESSED = 1,
    LV_PART_MAIN = 0,
    LV_EVENT_PRESSED = 2
};

typedef void (*lv_mock_flush_cb)(lv_display_t *display,
    const lv_area_t *area, uint8_t *bytes);
typedef void (*lv_mock_read_cb)(lv_indev_t *input, lv_indev_data_t *data);
typedef uint32_t (*lv_mock_tick_cb)(void);
typedef void (*lv_mock_event_cb)(lv_event_t *event);

void lv_init(void);
void lv_deinit(void);
void lv_tick_set_cb(lv_mock_tick_cb callback);
lv_display_t *lv_display_create(int32_t width, int32_t height);
void lv_display_delete(lv_display_t *display);
void lv_display_set_color_format(lv_display_t *display, int format);
uint32_t lv_draw_buf_width_to_stride(uint32_t width, int format);
void *lv_draw_buf_align(void *buffer, int format);
void lv_display_set_buffers(lv_display_t *display, uint8_t *first,
    uint8_t *second, size_t bytes, int render_mode);
void lv_display_set_flush_cb(lv_display_t *display, lv_mock_flush_cb callback);
void lv_display_flush_ready(lv_display_t *display);
void lv_display_set_flush_wait_cb(lv_display_t *display,
    void (*callback)(lv_display_t *));
lv_indev_t *lv_indev_create(void);
void lv_indev_delete(lv_indev_t *input);
void lv_indev_set_type(lv_indev_t *input, int type);
void lv_indev_set_display(lv_indev_t *input, lv_display_t *display);
void lv_indev_set_read_cb(lv_indev_t *input, lv_mock_read_cb callback);
uint32_t lv_timer_handler(void);
lv_obj_t *lv_screen_active(void);
lv_obj_t *lv_button_create(lv_obj_t *parent);
lv_obj_t *lv_label_create(lv_obj_t *parent);
void lv_obj_set_size(lv_obj_t *object, int32_t width, int32_t height);
void lv_obj_center(lv_obj_t *object);
void lv_label_set_text(lv_obj_t *object, const char *text);
void lv_obj_delete(lv_obj_t *object);
void lv_obj_set_style_bg_color(lv_obj_t *object, lv_color_t color, int part);
void lv_obj_set_style_radius(lv_obj_t *object, int32_t radius, int part);
void lv_obj_set_style_shadow_width(lv_obj_t *object, int32_t width, int part);
lv_color_t lv_color_hex(uint32_t value);
void lv_obj_add_event_cb(lv_obj_t *object, lv_mock_event_cb callback,
    int code, void *user_data);
lv_obj_t *lv_event_get_target_obj(lv_event_t *event);
void *lv_event_get_user_data(lv_event_t *event);
lv_obj_t *lv_obj_get_child(lv_obj_t *object, int32_t index);

// The GUI showcase exercises additional ordinary LVGL 9 widgets. These
// declarations let the host compiler check its real application source.
typedef uint32_t lv_event_code_t;
enum {
    LV_PART_INDICATOR = 1,
    LV_STATE_CHECKED = 1,
    LV_OPA_TRANSP = 0,
    LV_SIZE_CONTENT = -1,
    LV_RADIUS_CIRCLE = 32767,
    LV_OBJ_FLAG_SCROLLABLE = 1,
    LV_OBJ_FLAG_HIDDEN = 2,
    LV_OBJ_FLAG_CLICKABLE = 4,
    LV_FLEX_FLOW_ROW = 1,
    LV_FLEX_FLOW_COLUMN = 2,
    LV_DIR_VER = 2,
    LV_SCROLLBAR_MODE_ON = 1,
    LV_SCROLLBAR_MODE_ACTIVE = 2,
    LV_ALIGN_LEFT_MID = 1,
    LV_ALIGN_RIGHT_MID = 2,
    LV_ALIGN_TOP_LEFT = 3,
    LV_ALIGN_TOP_MID = 4,
    LV_ALIGN_TOP_RIGHT = 5,
    LV_ALIGN_CENTER = 6,
    LV_ALIGN_BOTTOM_MID = 7,
    LV_ALIGN_BOTTOM_RIGHT = 8,
    LV_ALIGN_BOTTOM_LEFT = 9,
    LV_ANIM_OFF = 0,
    LV_ROLLER_MODE_NORMAL = 0,
    LV_EVENT_CLICKED = 3,
    LV_EVENT_VALUE_CHANGED = 4,
    LV_EVENT_REFR_START = 5,
    LV_EVENT_RENDER_START = 6,
    LV_EVENT_REFR_READY = 7
};

int32_t lv_pct(int32_t value);
int32_t lv_display_get_horizontal_resolution(lv_display_t *display);
int32_t lv_display_get_vertical_resolution(lv_display_t *display);
void lv_display_add_event_cb(lv_display_t *display,
    lv_mock_event_cb callback, lv_event_code_t code, const char *data);
lv_event_code_t lv_event_get_code(lv_event_t *event);
lv_obj_t *lv_obj_create(lv_obj_t *parent);
lv_obj_t *lv_tabview_create(lv_obj_t *parent);
lv_obj_t *lv_tabview_add_tab(lv_obj_t *tabview, const char *name);
void lv_tabview_set_tab_bar_size(lv_obj_t *tabview, int32_t size);
void lv_obj_set_width(lv_obj_t *object, int32_t width);
void lv_obj_set_height(lv_obj_t *object, int32_t height);
void lv_obj_set_pos(lv_obj_t *object, int32_t x, int32_t y);
void lv_obj_align(lv_obj_t *object, int align, int32_t x, int32_t y);
void lv_obj_set_flex_flow(lv_obj_t *object, int flow);
void lv_obj_set_style_pad_all(lv_obj_t *object, int32_t size, int part);
void lv_obj_set_style_pad_row(lv_obj_t *object, int32_t size, int part);
void lv_obj_set_style_pad_column(lv_obj_t *object, int32_t size, int part);
void lv_obj_set_style_border_width(lv_obj_t *object, int32_t size, int part);
void lv_obj_set_style_bg_opa(lv_obj_t *object, int opacity, int part);
void lv_obj_set_style_transform_pivot_x(lv_obj_t *object,
    int32_t pivot, int part);
void lv_obj_set_style_transform_pivot_y(lv_obj_t *object,
    int32_t pivot, int part);
void lv_obj_set_style_transform_rotation(lv_obj_t *object,
    int32_t rotation, int part);
void lv_obj_set_style_text_color(lv_obj_t *object,
    lv_color_t colour, int part);
void lv_obj_set_scrollable(lv_obj_t *object, bool enabled);
void lv_obj_set_clickable(lv_obj_t *object, bool enabled);
void lv_obj_set_hidden(lv_obj_t *object, bool enabled);
void lv_obj_set_scroll_dir(lv_obj_t *object, int direction);
void lv_obj_set_scrollbar_mode(lv_obj_t *object, int mode);
void lv_obj_add_state(lv_obj_t *object, int state);
void lv_obj_remove_state(lv_obj_t *object, int state);
bool lv_obj_has_state(lv_obj_t *object, int state);
lv_obj_t *lv_bar_create(lv_obj_t *parent);
void lv_bar_set_range(lv_obj_t *bar, int32_t min, int32_t max);
void lv_bar_set_value(lv_obj_t *bar, int32_t value, int anim);
lv_obj_t *lv_slider_create(lv_obj_t *parent);
void lv_slider_set_range(lv_obj_t *slider, int32_t min, int32_t max);
void lv_slider_set_value(lv_obj_t *slider, int32_t value, int anim);
int32_t lv_slider_get_value(lv_obj_t *slider);
lv_obj_t *lv_dropdown_create(lv_obj_t *parent);
void lv_dropdown_set_options(lv_obj_t *dropdown, const char *options);
uint16_t lv_dropdown_get_selected(lv_obj_t *dropdown);
lv_obj_t *lv_switch_create(lv_obj_t *parent);
lv_obj_t *lv_roller_create(lv_obj_t *parent);
void lv_roller_set_options(lv_obj_t *roller,
    const char *options, int mode);
void lv_roller_set_selected(lv_obj_t *roller, uint16_t value, int anim);
void lv_roller_set_visible_row_count(lv_obj_t *roller, uint8_t rows);
uint16_t lv_roller_get_selected(lv_obj_t *roller);
lv_obj_t *lv_line_create(lv_obj_t *parent);
void lv_line_set_points(lv_obj_t *line,
    const lv_point_precise_t *points, uint32_t count);
void lv_obj_set_style_line_color(lv_obj_t *object,
    lv_color_t colour, int part);
void lv_obj_set_style_line_width(lv_obj_t *object,
    int32_t width, int part);
void lv_obj_set_style_line_rounded(lv_obj_t *object,
    bool rounded, int part);
lv_obj_t *lv_arc_create(lv_obj_t *parent);
void lv_arc_set_range(lv_obj_t *arc, int32_t min, int32_t max);
void lv_arc_set_value(lv_obj_t *arc, int32_t value);
int32_t lv_arc_get_value(lv_obj_t *arc);
lv_obj_t *lv_checkbox_create(lv_obj_t *parent);
void lv_checkbox_set_text(lv_obj_t *checkbox, const char *text);

// End of file.
