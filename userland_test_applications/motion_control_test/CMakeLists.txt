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

project(kct_motion_control_test)

kct_build_configuration_verify()

# The software LVGL renderer requires more stack than an ordinary
# ESP-IDF main task. An existing sdkconfig overrides sdkconfig.defaults.
if(DEFINED CONFIG_ESP_MAIN_TASK_STACK_SIZE AND
   CONFIG_ESP_MAIN_TASK_STACK_SIZE LESS 16384)
    message(FATAL_ERROR
        "The LVGL motion test needs a main task stack of at least "
        "16384 bytes. Increase ESP System Settings / Main task stack "
        "size in idf.py menuconfig and rebuild.")
endif()

# End of file.
