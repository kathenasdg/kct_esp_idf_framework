#
# File: CMakeLists.txt
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
#

cmake_minimum_required(VERSION 3.22)

# This integrated example targets the Guition board unless overridden by
# an explicit CMake option. Other profiles are never silently substituted.
if(NOT DEFINED KCT_MCU_CONTROLLER_BOARDS_DEVICE)
    set(KCT_MCU_CONTROLLER_BOARDS_DEVICE "guition_jc4827w543c"
        CACHE STRING "MCU controller-board YAML profile")
endif()

set(COMPONENTS main)

include("${CMAKE_CURRENT_LIST_DIR}/../../cmake/kct_component_discovery.cmake")

# Shared Debug/Release selection must precede ESP-IDF project initialisation.
include("${CMAKE_CURRENT_LIST_DIR}/../../cmake/kct_build_configuration.cmake")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)

project(kct_display_touch_and_sdcard_controller_test)

kct_build_configuration_verify()

# End of file.
