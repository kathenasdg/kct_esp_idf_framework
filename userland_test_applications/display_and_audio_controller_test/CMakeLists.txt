#
# File: CMakeLists.txt
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
#

cmake_minimum_required(VERSION 3.22)

# The supplied recording matches the standard Guition speaker profile.
# Select another display only when it declares compatible I2S output.
if(NOT DEFINED KCT_DEVICE_CONFIGURATION_DEVICE)
    set(KCT_DEVICE_CONFIGURATION_DEVICE "guition_jc4827w543c"
        CACHE STRING "Display and audio device YAML profile")
endif()
if(NOT DEFINED KCT_MCU_CONTROLLER_BOARDS_DEVICE)
    set(KCT_MCU_CONTROLLER_BOARDS_DEVICE "guition_jc4827w543c"
        CACHE STRING "MCU controller-board YAML profile")
endif()

set(COMPONENTS main)

include("${CMAKE_CURRENT_LIST_DIR}/../../cmake/kct_component_discovery.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/../../cmake/kct_build_configuration.cmake")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)

project(kct_display_and_audio_controller_test)
kct_build_configuration_verify()

# esp_audio_codec 2.6.2 exports a raw "-L <directory>" link item.
# Replace it after ESP-IDF has registered the managed component targets.
# Keep the downloaded component intact and preserve all other link items.
include("${CMAKE_CURRENT_LIST_DIR}/../../cmake/kct_audio_codec_link_paths.cmake")
kct_audio_codec_fix_link_paths()

# End of file.
