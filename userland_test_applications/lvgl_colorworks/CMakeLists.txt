#
# File: CMakeLists.txt
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
#

cmake_minimum_required(VERSION 3.22)

set(COMPONENTS main)

include("${CMAKE_CURRENT_LIST_DIR}/../../cmake/kct_component_discovery.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/../../cmake/kct_build_configuration.cmake")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)

project(kct_lvgl_colorworks)
kct_build_configuration_verify()

# The LVGL renderer runs in app_main. Reject an old sdkconfig with too
# little stack space; saved sdkconfig values override sdkconfig.defaults.
if(DEFINED CONFIG_ESP_MAIN_TASK_STACK_SIZE AND
   CONFIG_ESP_MAIN_TASK_STACK_SIZE LESS 24576)
    message(FATAL_ERROR
        "LVGL Colorworks needs a main task stack of at least 24576 bytes. "
        "Use idf.py menuconfig > ESP System Settings > Main task stack "
        "size, set 24576 or more, and rebuild.")
endif()

# End of file.
