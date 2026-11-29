#
# File: CMakeLists.txt
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
#

cmake_minimum_required(VERSION 3.22)

# Use the touch/display board that is already supported by the framework.
# Applications can override these options for another supported board.
if(NOT DEFINED KCT_DEVICE_CONFIGURATION_DEVICE)
    set(KCT_DEVICE_CONFIGURATION_DEVICE "guition_jc4827w543c"
        CACHE STRING "Display and touch YAML profile")
endif()
if(NOT DEFINED KCT_MCU_CONTROLLER_BOARDS_DEVICE)
    set(KCT_MCU_CONTROLLER_BOARDS_DEVICE "guition_jc4827w543c"
        CACHE STRING "MCU controller-board YAML profile")
endif()

set(COMPONENTS main)

include("${CMAKE_CURRENT_LIST_DIR}/../../cmake/kct_component_discovery.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/../../cmake/kct_build_configuration.cmake")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)

project(kct_lvgl_system_stop_button_test)
kct_build_configuration_verify()

# LVGL renders in app_main. A saved sdkconfig takes precedence over the
# defaults file, so reject an old stack size instead of risking a crash.
if(DEFINED CONFIG_ESP_MAIN_TASK_STACK_SIZE AND
   CONFIG_ESP_MAIN_TASK_STACK_SIZE LESS 16384)
    message(FATAL_ERROR
        "The LVGL STOP button needs a main task stack of at least "
        "16384 bytes. Open idf.py menuconfig, choose ESP System Settings "
        "then Main task stack size, set 16384 or more, and rebuild. "
        "An existing sdkconfig overrides sdkconfig.defaults.")
endif()

# End of file.
