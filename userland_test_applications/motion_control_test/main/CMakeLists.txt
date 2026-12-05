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

target_compile_options(${COMPONENT_LIB} PRIVATE -std=gnu17 -Wall -Wextra -Werror)

include("${CMAKE_CURRENT_LIST_DIR}/../../../cmake/kct_resource_configuration.cmake")
kct_generate_resource_configuration("${CMAKE_CURRENT_BINARY_DIR}/kct_generated")
target_include_directories(${COMPONENT_LIB} PRIVATE
    "${CMAKE_CURRENT_BINARY_DIR}/kct_generated")

# End of file.
