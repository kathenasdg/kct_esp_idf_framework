#
# File: CMakeLists.txt
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
#

cmake_minimum_required(VERSION 3.22)

set(COMPONENTS main)

set(KCT_DEVICE_CONFIGURATION_DEVICE "guition_jc4827w543c" CACHE STRING
    "Device YAML profile used by the display controller test")
set_property(CACHE KCT_DEVICE_CONFIGURATION_DEVICE PROPERTY STRINGS
    guition_jc4827w543c generic)

include("${CMAKE_CURRENT_LIST_DIR}/../../cmake/kct_component_discovery.cmake")

# Shared Debug/Release selection must precede ESP-IDF project initialisation.
include("${CMAKE_CURRENT_LIST_DIR}/../../cmake/kct_build_configuration.cmake")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)

project(kct_display_controller_test)

kct_build_configuration_verify()

# End of file.
