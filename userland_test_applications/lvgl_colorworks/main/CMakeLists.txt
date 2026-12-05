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
        "colorworks_animation.c"
    INCLUDE_DIRS
        "."
    REQUIRES
        freertos
        esp_common
        esp_timer
        kct_device_session
        kct_lvgl_system
)

target_compile_options(${COMPONENT_LIB} PRIVATE -std=gnu17 -Wall -Wextra -Werror)

# End of file.
