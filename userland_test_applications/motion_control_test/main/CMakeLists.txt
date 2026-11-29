#
# File: CMakeLists.txt
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
#

idf_component_register(
    SRCS
        "main.c"
        "motion_visual_sample.c"
        "motion_wrist_illustration.c"
    INCLUDE_DIRS
        "."
    REQUIRES
        esp_common
        esp_timer
        freertos
        log
        kct_device_session
        kct_lvgl_system
        kct_motion_control
)

target_compile_options(${COMPONENT_LIB} PRIVATE -std=gnu17 -Wall -Wextra)

# End of file.
