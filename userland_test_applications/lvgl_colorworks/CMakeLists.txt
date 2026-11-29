#
# File: CMakeLists.txt
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
#

cmake_minimum_required(VERSION 3.22)

# Default to the supported Guition display and controller-board profiles.
# A different board must be selected with its actual hardware profiles.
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
