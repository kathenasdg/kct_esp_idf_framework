#
# File: CMakeLists.txt
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
#

cmake_minimum_required(VERSION 3.22)

set(COMPONENTS main)

# Do not assume the target is a Keyestudio board if none was selected.
# CMake retains an explicitly supplied board choice across reconfiguration.
set(KCT_MCU_CONTROLLER_BOARDS_DEVICE "generic" CACHE STRING
    "Controller-board YAML profile")

include("${CMAKE_CURRENT_LIST_DIR}/../../cmake/kct_component_discovery.cmake")

# Shared Debug/Release selection must precede ESP-IDF project initialisation.
include("${CMAKE_CURRENT_LIST_DIR}/../../cmake/kct_build_configuration.cmake")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)

project(kct_mcu_controller_boards_test)

kct_build_configuration_verify()

# End of file.
