#
# File: CMakeLists.txt
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
#

idf_component_register(
    SRCS
        "src/kct_lvgl_system.c"
    INCLUDE_DIRS
        "include"
    REQUIRES
        esp_common
        esp_timer
        heap
        lvgl
        kct_display_controllers
        kct_touch_display_controller
)

target_compile_options(${COMPONENT_LIB} PRIVATE -std=gnu17 -Wall -Wextra)

# End of file.
