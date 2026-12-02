///
/// @file main.c
///
/// @brief Touch-friendly LVGL 9 controls and live drawing performance test.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "kct_device_session.h"
#include "kct_lvgl_system.h"
#include "overkill_fps.h"

// All GUI work stays on app_main. Static storage avoids large stack objects.
// This application simulates controls; it does not operate any machinery.
typedef struct {
    kct_overkill_fps fps;
    lv_obj_t *fps_label;
    lv_obj_t *status_label;
    lv_obj_t *progress;
    lv_obj_t *level_label;
    lv_obj_t *level_slider;
    lv_obj_t *auto_switch;
    lv_obj_t *run_button;
    lv_obj_t *stop_button;
    lv_obj_t *theme_dropdown;
    lv_obj_t *speed_roller;
    lv_obj_t *arc;
    lv_obj_t *arc_label;
    lv_obj_t *radio_one;
    lv_obj_t *radio_two;
    lv_obj_t *radio_three;
    lv_obj_t *selection_label;
    lv_obj_t *checks_label;
    bool playing;
    bool forwards;
    int32_t level;
    int64_t last_step_milliseconds;
} kct_overkill_demo;

static kct_overkill_demo demo = {0};
static kct_device_session device = {0};
static kct_lvgl_system graphics = {0};

static const uint32_t dark_colour = 0x121B2Bu;
static const uint32_t card_colour = 0x223149u;
static const uint32_t text_colour = 0xF1F6FFu;
static const uint32_t muted_colour = 0xAFC3D9u;
static const uint32_t aqua_colour = 0x20D6CAu;
static const uint32_t red_colour = 0xEE5965u;

/// @brief Create a readable label using a colour suitable for dark panels.
static lv_obj_t *make_label(lv_obj_t *parent, const char *text,
    uint32_t colour)
{
    lv_obj_t *label = lv_label_create(parent);
    if(label != NULL) {
        lv_label_set_text(label, text);
        lv_obj_set_style_text_color(label, lv_color_hex(colour), 0);
    }
    return label;
}

/// @brief Create a simple panel without shadows or costly rounded masks.
static lv_obj_t *make_panel(lv_obj_t *parent, const char *title)
{
    lv_obj_t *panel = lv_obj_create(parent);
    if(panel == NULL) {
        return NULL;
    }
    lv_obj_set_width(panel, lv_pct(100));
    lv_obj_set_height(panel, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(panel, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(panel, 10, 0);
    lv_obj_set_style_pad_row(panel, 8, 0);
    lv_obj_set_style_radius(panel, 0, 0);
    lv_obj_set_style_shadow_width(panel, 0, 0);
    lv_obj_set_style_border_width(panel, 0, 0);
    lv_obj_set_style_bg_color(panel, lv_color_hex(card_colour), 0);
    lv_obj_remove_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
    if(make_label(panel, title, aqua_colour) == NULL) {
        return NULL;
    }
    return panel;
}

/// @brief Build a compact row inside a panel.
static lv_obj_t *make_row(lv_obj_t *parent)
{
    lv_obj_t *row = lv_obj_create(parent);
    if(row == NULL) {
        return NULL;
    }
    lv_obj_set_width(row, lv_pct(100));
    lv_obj_set_height(row, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_all(row, 0, 0);
    lv_obj_set_style_pad_column(row, 8, 0);
    lv_obj_set_style_border_width(row, 0, 0);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
    lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    return row;
}

/// @brief Make a flat, easy-to-tap button, including its text label.
static lv_obj_t *make_button(lv_obj_t *parent, const char *text,
    uint32_t colour)
{
    lv_obj_t *button = lv_button_create(parent);
    if(button == NULL) {
        return NULL;
    }
    lv_obj_set_size(button, lv_pct(48), 42);
    lv_obj_set_style_radius(button, 0, 0);
    lv_obj_set_style_shadow_width(button, 0, 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(colour), 0);
    lv_obj_t *label = make_label(button, text, text_colour);
    if(label != NULL) {
        lv_obj_center(label);
    }
    return button;
}

/// @brief Display short, plain-English feedback after a control changes.
static void set_status(const char *message)
{
    // Setting identical text invalidates a label without changing its look.
    // Keep the last value so a frequently called status API costs nothing.
    static char last_status[96] = {0};
    if(demo.status_label != NULL && message != NULL &&
        strcmp(last_status, message) != 0) {
        lv_label_set_text(demo.status_label, message);
        snprintf(last_status, sizeof(last_status), "%s", message);
    }
}

/// @brief Update the bar and numeric label only when the value changes.
static void set_level(int32_t value)
{
    if(value < 0) value = 0;
    if(value > 100) value = 100;
    if(demo.level == value && demo.level_label != NULL &&
        demo.progress != NULL) {
        return;
    }
    demo.level = value;
    if(demo.progress != NULL) {
        lv_bar_set_value(demo.progress, value, LV_ANIM_OFF);
    }
    if(demo.level_label != NULL) {
        char reading[32];
        snprintf(reading, sizeof(reading), "Level: %ld%%", (long)value);
        lv_label_set_text(demo.level_label, reading);
    }
}

/// @brief Let the slider move the progress bar directly.
static void slider_changed(lv_event_t *event)
{
    lv_obj_t *slider = lv_event_get_target_obj(event);
    set_level(lv_slider_get_value(slider));
    demo.playing = false;
    set_status("Manual slider control");
}

/// @brief Start the simulated progress animation.
static void run_pressed(lv_event_t *event)
{
    (void)event;
    demo.playing = true;
    set_status("RUNNING  /  simulated output");
}

/// @brief Stop only this on-screen demonstration, never physical equipment.
static void stop_pressed(lv_event_t *event)
{
    (void)event;
    demo.playing = false;
    set_status("STOPPED  /  demonstration only");
}

/// @brief Apply a colour preset to the most visible controls.
static void theme_changed(lv_event_t *event)
{
    uint16_t selected = lv_dropdown_get_selected(
        lv_event_get_target_obj(event));
    uint32_t accent = aqua_colour;
    const char *message = "Theme: Ocean";
    if(selected == 1u) {
        accent = 0xFF9F67u;
        message = "Theme: Sunset";
    } else if(selected == 2u) {
        accent = 0xA1E66Cu;
        message = "Theme: Lime";
    } else if(selected == 3u) {
        accent = 0xB88DFFu;
        message = "Theme: Violet";
    }
    lv_obj_set_style_bg_color(demo.progress,
        lv_color_hex(accent), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(demo.level_slider,
        lv_color_hex(accent), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(demo.run_button,
        lv_color_hex(accent), LV_PART_MAIN);
    set_status(message);
}

/// @brief Show when the automatic progress option is enabled.
static void automatic_changed(lv_event_t *event)
{
    bool enabled = lv_obj_has_state(lv_event_get_target_obj(event),
        LV_STATE_CHECKED);
    set_status(enabled ? "Auto progress enabled" :
        "Auto progress disabled");
}

/// @brief Change the simulated progress speed through a roller.
static void speed_changed(lv_event_t *event)
{
    uint16_t choice = lv_roller_get_selected(
        lv_event_get_target_obj(event));
    set_status(choice == 0u ? "Speed: Calm" :
        (choice == 1u ? "Speed: Normal" : "Speed: Fast"));
}

/// @brief Keep the arc value visible without changing the progress control.
static void arc_changed(lv_event_t *event)
{
    int32_t value = lv_arc_get_value(lv_event_get_target_obj(event));
    char reading[32];
    snprintf(reading, sizeof(reading), "Dial: %ld", (long)value);
    lv_label_set_text(demo.arc_label, reading);
    set_status("Rotary dial adjusted");
}

/// @brief Make three radio-style checkboxes mutually exclusive.
static void radio_changed(lv_event_t *event)
{
    lv_obj_t *chosen = lv_event_get_target_obj(event);
    lv_obj_t *options[3] = {
        demo.radio_one, demo.radio_two, demo.radio_three
    };
    for(size_t index = 0u; index < 3u; index++) {
        if(options[index] == chosen) {
            lv_obj_add_state(options[index], LV_STATE_CHECKED);
        } else {
            lv_obj_remove_state(options[index], LV_STATE_CHECKED);
        }
    }
    const char *name = chosen == demo.radio_one ? "Normal" :
        (chosen == demo.radio_two ? "Eco" : "Sport");
    lv_label_set_text(demo.selection_label, name);
    set_status("Radio selection updated");
}

/// @brief Show checkbox changes; no radios or external devices are started.
static void checkbox_changed(lv_event_t *event)
{
    (void)event;
    lv_label_set_text(demo.checks_label, "Options updated");
    set_status("Checkbox updated (simulated)");
}

/// @brief Track LVGL drawing events, not the speed of the while loop.
static void display_event(lv_event_t *event)
{
    lv_event_code_t code = lv_event_get_code(event);
    if(code == LV_EVENT_REFR_START) {
        kct_overkill_fps_refresh_started(&demo.fps);
    } else if(code == LV_EVENT_RENDER_START) {
        kct_overkill_fps_render_started(&demo.fps);
    } else if(code == LV_EVENT_REFR_READY) {
        kct_overkill_fps_refresh_finished(&demo.fps);
    }
}

/// @brief Give each tab a dark background and an obvious scroll bar.
static void prepare_tab(lv_obj_t *tab)
{
    lv_obj_set_flex_flow(tab, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(tab, 8, 0);
    lv_obj_set_style_pad_row(tab, 8, 0);
    lv_obj_set_style_bg_color(tab, lv_color_hex(dark_colour), 0);
    lv_obj_set_scroll_dir(tab, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(tab, LV_SCROLLBAR_MODE_ACTIVE);
}

/// @brief Build the primary performance and button page.
static bool build_dashboard(lv_obj_t *tab)
{
    lv_obj_t *intro = make_panel(tab, "CONTROL DECK  //  LIVE TEST");
    if(intro == NULL) {
        return false;
    }
    demo.status_label = make_label(intro,
        "READY  /  Touch any control", text_colour);

    lv_obj_t *actions = make_panel(tab, "QUICK ACTIONS");
    lv_obj_t *row = actions == NULL ? NULL : make_row(actions);
    if(row == NULL) {
        return false;
    }
    demo.run_button = make_button(row, "START", 0x138D8Du);
    demo.stop_button = make_button(row, "STOP", red_colour);
    if(demo.run_button == NULL || demo.stop_button == NULL) {
        return false;
    }
    lv_obj_add_event_cb(demo.run_button, run_pressed,
        LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(demo.stop_button, stop_pressed,
        LV_EVENT_CLICKED, NULL);

    lv_obj_t *control = make_panel(tab, "PROGRESS  //  LIVE OUTPUT");
    if(control == NULL) {
        return false;
    }
    demo.level_label = make_label(control, "Level: 35%", text_colour);
    demo.progress = lv_bar_create(control);
    demo.level_slider = lv_slider_create(control);
    if(demo.level_label == NULL || demo.progress == NULL ||
       demo.level_slider == NULL || demo.status_label == NULL) {
        return false;
    }
    lv_obj_set_size(demo.progress, lv_pct(100), 18);
    lv_obj_set_width(demo.level_slider, lv_pct(100));
    lv_bar_set_range(demo.progress, 0, 100);
    lv_slider_set_range(demo.level_slider, 0, 100);
    lv_slider_set_value(demo.level_slider, 35, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(demo.progress,
        lv_color_hex(aqua_colour), LV_PART_INDICATOR);
    lv_obj_add_event_cb(demo.level_slider, slider_changed,
        LV_EVENT_VALUE_CHANGED, NULL);
    set_level(35);
    make_label(control, "Slide to set the level; START animates it.",
        muted_colour);
    return true;
}

/// @brief Build dropdown, switch, roller and rotary dial demonstrations.
static bool build_controls(lv_obj_t *tab)
{
    lv_obj_t *panel = make_panel(tab, "PALETTE  //  DROP-DOWN MENU");
    if(panel == NULL) {
        return false;
    }
    demo.theme_dropdown = lv_dropdown_create(panel);
    if(demo.theme_dropdown == NULL) {
        return false;
    }
    lv_dropdown_set_options(demo.theme_dropdown,
        "Ocean\nSunset\nLime\nViolet");
    lv_obj_set_width(demo.theme_dropdown, lv_pct(100));
    lv_obj_add_event_cb(demo.theme_dropdown, theme_changed,
        LV_EVENT_VALUE_CHANGED, NULL);

    panel = make_panel(tab, "AUTO MODE  //  SWITCH");
    lv_obj_t *row = panel == NULL ? NULL : make_row(panel);
    if(row == NULL) {
        return false;
    }
    demo.auto_switch = lv_switch_create(row);
    if(demo.auto_switch == NULL) {
        return false;
    }
    lv_obj_add_state(demo.auto_switch, LV_STATE_CHECKED);
    lv_obj_add_event_cb(demo.auto_switch, automatic_changed,
        LV_EVENT_VALUE_CHANGED, NULL);
    make_label(row, "Animate progress when START is on", muted_colour);

    panel = make_panel(tab, "ANIMATION SPEED  //  ROLLER");
    if(panel == NULL) {
        return false;
    }
    demo.speed_roller = lv_roller_create(panel);
    if(demo.speed_roller == NULL) {
        return false;
    }
    lv_roller_set_options(demo.speed_roller,
        "Calm\nNormal\nFast", LV_ROLLER_MODE_NORMAL);
    lv_roller_set_selected(demo.speed_roller, 1, LV_ANIM_OFF);
    lv_roller_set_visible_row_count(demo.speed_roller, 3);
    lv_obj_set_width(demo.speed_roller, lv_pct(100));
    lv_obj_add_event_cb(demo.speed_roller, speed_changed,
        LV_EVENT_VALUE_CHANGED, NULL);

    panel = make_panel(tab, "ROTARY INPUT  //  ARC");
    if(panel == NULL) {
        return false;
    }
    demo.arc_label = make_label(panel, "Dial: 45", text_colour);
    demo.arc = lv_arc_create(panel);
    if(demo.arc_label == NULL || demo.arc == NULL) {
        return false;
    }
    lv_obj_set_size(demo.arc, 110, 110);
    lv_arc_set_range(demo.arc, 0, 100);
    lv_arc_set_value(demo.arc, 45);
    lv_obj_add_event_cb(demo.arc, arc_changed,
        LV_EVENT_VALUE_CHANGED, NULL);
    return true;
}

/// @brief Create a radio-like checkbox with a circular marker.
static lv_obj_t *make_radio(lv_obj_t *parent, const char *name)
{
    lv_obj_t *radio = lv_checkbox_create(parent);
    if(radio != NULL) {
        lv_checkbox_set_text(radio, name);
        lv_obj_set_style_radius(radio, LV_RADIUS_CIRCLE,
            LV_PART_INDICATOR);
        lv_obj_add_event_cb(radio, radio_changed,
            LV_EVENT_VALUE_CHANGED, NULL);
    }
    return radio;
}

/// @brief Build checkbox, exclusive radio and real scrolling tests.
static bool build_inputs(lv_obj_t *tab)
{
    lv_obj_t *panel = make_panel(tab, "CHECKBOXES  //  MULTIPLE CHOICES");
    if(panel == NULL) {
        return false;
    }
    const char *choices[3] = {
        "Show grid", "Enable alerts", "Show hints"
    };
    for(size_t index = 0u; index < 3u; index++) {
        lv_obj_t *check = lv_checkbox_create(panel);
        if(check == NULL) {
            return false;
        }
        lv_checkbox_set_text(check, choices[index]);
        lv_obj_add_event_cb(check, checkbox_changed,
            LV_EVENT_VALUE_CHANGED, NULL);
    }
    demo.checks_label = make_label(panel, "Choose any combination",
        muted_colour);

    panel = make_panel(tab, "RADIO CHOICES  //  PICK ONE");
    if(panel == NULL) {
        return false;
    }
    demo.radio_one = make_radio(panel, "Normal");
    demo.radio_two = make_radio(panel, "Eco");
    demo.radio_three = make_radio(panel, "Sport");
    if(demo.radio_one == NULL || demo.radio_two == NULL ||
       demo.radio_three == NULL) {
        return false;
    }
    lv_obj_add_state(demo.radio_one, LV_STATE_CHECKED);
    demo.selection_label = make_label(panel, "Normal", aqua_colour);

    panel = make_panel(tab, "SCROLL TEST  //  DRAG THE LIST");
    if(panel == NULL) {
        return false;
    }
    lv_obj_t *list = lv_obj_create(panel);
    if(list == NULL) {
        return false;
    }
    lv_obj_set_size(list, lv_pct(100), 145);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(list, 8, 0);
    lv_obj_set_style_pad_row(list, 7, 0);
    lv_obj_set_style_bg_color(list, lv_color_hex(dark_colour), 0);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_ON);
    for(unsigned int number = 1u; number <= 12u; number++) {
        char item[40];
        snprintf(item, sizeof(item), "%02u  /  Touch scroll row", number);
        if(make_label(list, item, muted_colour) == NULL) {
            return false;
        }
    }
    return demo.selection_label != NULL && demo.checks_label != NULL;
}

/// @brief Create a fixed header and three independently scrolling tabs.
static bool build_screen(void)
{
    int32_t width = lv_display_get_horizontal_resolution(
        graphics.lvgl_display);
    int32_t height = lv_display_get_vertical_resolution(
        graphics.lvgl_display);
    if(width < 260 || height < 180) {
        printf("The GUI showcase needs a display of at least 260 x 180.\n");
        return false;
    }

    lv_obj_t *screen = lv_screen_active();
    lv_obj_set_style_bg_color(screen, lv_color_hex(dark_colour), 0);
    lv_obj_set_style_pad_all(screen, 0, 0);

    // Keep the FPS number fixed while the individual tab pages scroll.
    lv_obj_t *header = lv_obj_create(screen);
    if(header == NULL) {
        return false;
    }
    lv_obj_set_size(header, width, 40);
    lv_obj_set_pos(header, 0, 0);
    lv_obj_set_style_pad_all(header, 6, 0);
    lv_obj_set_style_radius(header, 0, 0);
    lv_obj_set_style_border_width(header, 0, 0);
    lv_obj_set_style_bg_color(header, lv_color_hex(card_colour), 0);
    lv_obj_remove_flag(header, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *title = make_label(header, "KCT  /  GUI OVERKILL",
        text_colour);
    if(title == NULL) {
        return false;
    }
    lv_obj_align(title, LV_ALIGN_LEFT_MID, 4, 0);
    demo.fps_label = make_label(header, "DRAW 0 FPS", aqua_colour);
    if(demo.fps_label == NULL) {
        return false;
    }
    lv_obj_align(demo.fps_label, LV_ALIGN_RIGHT_MID, -4, 0);

    lv_obj_t *tabs = lv_tabview_create(screen);
    if(tabs == NULL) {
        return false;
    }
    lv_obj_set_pos(tabs, 0, 40);
    lv_obj_set_size(tabs, width, height - 40);
    lv_tabview_set_tab_bar_size(tabs, 36);
    lv_obj_t *dashboard = lv_tabview_add_tab(tabs, "LIVE");
    lv_obj_t *controls = lv_tabview_add_tab(tabs, "CONTROLS");
    lv_obj_t *inputs = lv_tabview_add_tab(tabs, "INPUTS");
    if(dashboard == NULL || controls == NULL || inputs == NULL) {
        return false;
    }
    prepare_tab(dashboard);
    prepare_tab(controls);
    prepare_tab(inputs);
    return build_dashboard(dashboard) && build_controls(controls) &&
        build_inputs(inputs);
}

/// @brief Move a bounded progress value without using floating-point maths.
static void update_simulation(int64_t now_milliseconds)
{
    if(!demo.playing || demo.auto_switch == NULL ||
       !lv_obj_has_state(demo.auto_switch, LV_STATE_CHECKED)) {
        demo.last_step_milliseconds = now_milliseconds;
        return;
    }
    uint16_t speed = lv_roller_get_selected(demo.speed_roller);
    int64_t step_period_milliseconds = speed == 0u ? 240 :
        (speed == 1u ? 100 : 45);
    if(now_milliseconds - demo.last_step_milliseconds < step_period_milliseconds) {
        return;
    }
    demo.last_step_milliseconds = now_milliseconds;
    int32_t next = demo.level + (demo.forwards ? 2 : -2);
    if(next >= 100) {
        next = 100;
        demo.forwards = false;
    } else if(next <= 0) {
        next = 0;
        demo.forwards = true;
    }
    set_level(next);
    if(lv_slider_get_value(demo.level_slider) != next) {
        lv_slider_set_value(demo.level_slider, next, LV_ANIM_OFF);
    }
}

/// @brief Run the showcase without a hidden LVGL task or a busy loop.
void app_main(void)
{
    // The application requires a screen and touch, but no SD card.
    esp_err_t result = kct_device_session_initialize(&device, false);
    if(result != ESP_OK) {
        printf("Hardware setup failed: %s\n", esp_err_to_name(result));
        kct_device_session_deinitialize(&device);
        return;
    }
    result = kct_lvgl_system_initialize_touch_display(&graphics,
        &device.touch_display);
    if(result != ESP_OK) {
        printf("LVGL setup failed: %s\n", esp_err_to_name(result));
        kct_device_session_deinitialize(&device);
        return;
    }

    kct_overkill_fps_start(&demo.fps, esp_timer_get_time() / 1000);
    demo.forwards = true;
    // LVGL fires refresh events even when no pixels were drawn. Pair a
    // rendering event with refresh completion before counting a frame.
    lv_display_add_event_cb(graphics.lvgl_display, display_event,
        LV_EVENT_REFR_START, NULL);
    lv_display_add_event_cb(graphics.lvgl_display, display_event,
        LV_EVENT_RENDER_START, NULL);
    lv_display_add_event_cb(graphics.lvgl_display, display_event,
        LV_EVENT_REFR_READY, NULL);

    if(!build_screen()) {
        printf("Unable to create the LVGL showcase screen.\n");
        kct_lvgl_system_deinitialize(&graphics);
        kct_device_session_deinitialize(&device);
        return;
    }

    printf("LVGL GUI Overkill: touch controls and watch DRAW FPS.\n");
    while(true) {
        uint32_t next_delay_milliseconds = 10u;
        result = kct_lvgl_system_process(&graphics, &next_delay_milliseconds);
        if(result != ESP_OK) {
            printf("LVGL update failed: %s\n", esp_err_to_name(result));
            break;
        }

        int64_t now_milliseconds = esp_timer_get_time() / 1000;
        update_simulation(now_milliseconds);
        if(kct_overkill_fps_sample(&demo.fps, now_milliseconds)) {
            char fps_text[32];
            snprintf(fps_text, sizeof(fps_text), "DRAW %lu FPS",
                (unsigned long)demo.fps.last_frames_per_second);
            static uint32_t displayed_fps = UINT32_MAX;
            if(displayed_fps != demo.fps.last_frames_per_second) {
                lv_label_set_text(demo.fps_label, fps_text);
                displayed_fps = demo.fps.last_frames_per_second;
            }
        }

        // Check the minimum remaining stack after LVGL returns from drawing.
        // ESP-IDF on this target reports the high-water mark in bytes.
        static bool stack_reported = false;
        if(!stack_reported && now_milliseconds > 2000) {
            unsigned long remaining =
                (unsigned long)uxTaskGetStackHighWaterMark(NULL);
            printf("GUI main task minimum free stack: %lu bytes\n",
                remaining);
            if(remaining < 2048u) {
                printf("WARNING: increase the main task stack size.\n");
            }
            stack_reported = true;
        }

        TickType_t ticks = pdMS_TO_TICKS(next_delay_milliseconds);
        vTaskDelay(ticks > 0u ? ticks : 1u);
    }

    // Hardware belongs to the session; always remove LVGL first.
    kct_lvgl_system_deinitialize(&graphics);
    kct_device_session_deinitialize(&device);
}

// End of file.
