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

project(kct_sdcard_test)

kct_build_configuration_verify()

# End of file.
