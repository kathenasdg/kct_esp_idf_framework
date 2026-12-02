#
# File: CMakeLists.txt
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
#

idf_component_register(
    SRCS
        "src/kct_motion_control.c"
        "src/kct_motion_kinematics.c"
    INCLUDE_DIRS
        "include"
    REQUIRES
        esp_common
)

target_compile_options(${COMPONENT_LIB} PRIVATE
    -std=gnu17 -Wall -Wextra -Werror)

include("${CMAKE_CURRENT_LIST_DIR}/../../cmake/kct_resource_configuration.cmake")
kct_generate_resource_configuration("${CMAKE_CURRENT_BINARY_DIR}/kct_generated")
target_include_directories(${COMPONENT_LIB} PRIVATE
    "${CMAKE_CURRENT_BINARY_DIR}/kct_generated")

# End of file.
