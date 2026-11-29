#
# File: CMakeLists.txt
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
#

# USB Host Mass Storage test. Select a native USB OTG-capable ESP target.

cmake_minimum_required(VERSION 3.22)

set(COMPONENTS main)

include("${CMAKE_CURRENT_LIST_DIR}/../../cmake/kct_component_discovery.cmake")

include("${CMAKE_CURRENT_LIST_DIR}/../../cmake/kct_build_configuration.cmake")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)

project(kct_usb_storage_test)

kct_build_configuration_verify()

# End of file.
