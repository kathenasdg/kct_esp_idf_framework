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

project(kct_lvgl_system_gui_overkill)
kct_build_configuration_verify()

# LVGL renders in app_main. A saved sdkconfig takes precedence over the
# defaults file, so reject an old stack size instead of risking a crash.
if(DEFINED CONFIG_ESP_MAIN_TASK_STACK_SIZE AND
   CONFIG_ESP_MAIN_TASK_STACK_SIZE LESS 24576)
    message(FATAL_ERROR
        "The LVGL GUI showcase needs a main task stack of at least "
        "24576 bytes. Open idf.py menuconfig, choose ESP System Settings "
        "then Main task stack size, set 24576 or more, and rebuild. "
        "An existing sdkconfig overrides sdkconfig.defaults.")
endif()

# End of file.
