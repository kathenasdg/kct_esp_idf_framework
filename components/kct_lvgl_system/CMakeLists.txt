#
# File: CMakeLists.txt
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
#

if(KCT_LVGL_ASYNC_FLUSH)
    set(_kct_flush_source "src/kct_lvgl_system_flush_async.c")
else()
    set(_kct_flush_source "src/kct_lvgl_system_flush_sync.c")
endif()

idf_component_register(
    SRCS
        "src/kct_lvgl_system.c"
        "src/kct_lvgl_system_events.c"
        ${_kct_flush_source}
    INCLUDE_DIRS
        "include"
    REQUIRES
        esp_common
        esp_timer
        heap
        freertos
        lvgl
        kct_display_controllers
        kct_touch_display_controller
)

target_compile_options(${COMPONENT_LIB} PRIVATE -std=gnu17 -Wall -Wextra -Werror)

include("${CMAKE_CURRENT_LIST_DIR}/../../cmake/kct_resource_configuration.cmake")
kct_generate_resource_configuration("${CMAKE_CURRENT_BINARY_DIR}/kct_generated")
target_include_directories(${COMPONENT_LIB} PRIVATE
    "${CMAKE_CURRENT_BINARY_DIR}/kct_generated")

# End of file.
