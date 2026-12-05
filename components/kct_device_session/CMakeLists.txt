#
# File: CMakeLists.txt
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
#

idf_component_register(
    SRCS
        "src/kct_device_session.c"
    INCLUDE_DIRS
        "include"
    REQUIRES
        esp_common
        kct_touch_display_controller
        kct_storage_controllers
        kct_device_configuration
)

target_compile_options(${COMPONENT_LIB} PRIVATE -std=gnu17 -Wall -Wextra -Werror)

# End of file.
