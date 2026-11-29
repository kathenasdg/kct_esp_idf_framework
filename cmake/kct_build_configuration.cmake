#
# File: cmake/kct_build_configuration.cmake
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
#

# Include this file from the top-level CMakeLists.txt of an ESP-IDF project,
# before including ESP-IDF's project.cmake. This keeps compiler optimisation
# under ESP-IDF Kconfig control rather than applying conflicting -O options
# to individual KCT components.

set(KCT_BUILD_TYPE "debug" CACHE STRING
    "KCT firmware build mode: debug (default) or release")

string(TOLOWER "${KCT_BUILD_TYPE}" _kct_requested_build_type)

if(NOT _kct_requested_build_type STREQUAL "debug" AND
   NOT _kct_requested_build_type STREQUAL "release")
    message(FATAL_ERROR
        "Invalid KCT_BUILD_TYPE='${KCT_BUILD_TYPE}'. "
        "Choose 'debug' or 'release'.")
endif()

# Normalise the spelling used in cache, filenames and subsequent tests.
set(KCT_BUILD_TYPE "${_kct_requested_build_type}" CACHE STRING
    "KCT firmware build mode: debug (default) or release" FORCE)
set_property(CACHE KCT_BUILD_TYPE PROPERTY STRINGS debug release)

# Keep the existing sdkconfig as the default Debug configuration.
# Release uses an independent sdkconfig.release, so a cached Debug
# optimisation choice cannot silently override the Release defaults.
# ESP-IDF honours SDKCONFIG when supplied before project.cmake.
if(KCT_BUILD_TYPE STREQUAL "debug")
    set(SDKCONFIG "${CMAKE_SOURCE_DIR}/sdkconfig")
else()
    set(SDKCONFIG "${CMAKE_SOURCE_DIR}/sdkconfig.release")
endif()

# Preserve project- or user-specified Kconfig defaults and apply the selected
# mode's optimisation and logging choices last. ESP-IDF applies defaults only
# to settings not already recorded in the selected sdkconfig file.
if(NOT DEFINED SDKCONFIG_DEFAULTS)
    if(DEFINED ENV{SDKCONFIG_DEFAULTS} AND
       NOT "$ENV{SDKCONFIG_DEFAULTS}" STREQUAL "")
        set(SDKCONFIG_DEFAULTS "$ENV{SDKCONFIG_DEFAULTS}")
    elseif(EXISTS "${CMAKE_SOURCE_DIR}/sdkconfig.defaults")
        set(SDKCONFIG_DEFAULTS "${CMAKE_SOURCE_DIR}/sdkconfig.defaults")
    else()
        set(SDKCONFIG_DEFAULTS "")
    endif()
endif()

list(APPEND SDKCONFIG_DEFAULTS
    "${CMAKE_CURRENT_LIST_DIR}/sdkconfig.${KCT_BUILD_TYPE}.defaults")

message(STATUS "KCT build mode: ${KCT_BUILD_TYPE}")
message(STATUS "KCT ESP-IDF configuration: ${SDKCONFIG}")

# Run this verification immediately after project(). The separate sdkconfig
# files avoid cross-mode contamination, but menuconfig can change a previously
# selected optimisation level. Reject mismatches for both build modes.
function(kct_build_configuration_verify)
    if(KCT_BUILD_TYPE STREQUAL "debug")
        set(_kct_debug_mismatches "")
        if(NOT CONFIG_COMPILER_OPTIMIZATION_DEBUG)
            list(APPEND _kct_debug_mismatches
                "application (CONFIG_COMPILER_OPTIMIZATION_DEBUG)")
        endif()
        if(NOT CONFIG_BOOTLOADER_COMPILER_OPTIMIZATION_DEBUG)
            list(APPEND _kct_debug_mismatches
                "bootloader (CONFIG_BOOTLOADER_COMPILER_OPTIMIZATION_DEBUG)")
        endif()
        if(_kct_debug_mismatches)
            string(JOIN ", " _kct_debug_missing ${_kct_debug_mismatches})
            message(FATAL_ERROR
                "KCT debug build requires ESP-IDF Debug (-Og) optimisation "
                "for both the application and bootloader. Missing settings: "
                "${_kct_debug_missing}. Correct ${SDKCONFIG}, or back it "
                "up and remove it to regenerate from framework defaults.")
        endif()
    else()
        if(NOT CONFIG_COMPILER_OPTIMIZATION_PERF OR
           NOT CONFIG_BOOTLOADER_COMPILER_OPTIMIZATION_PERF)
            message(FATAL_ERROR
                "KCT release build requires ESP-IDF Performance (-O2) "
                "optimisation for both the application and bootloader. "
                "Restore those choices with idf.py menuconfig, or remove "
                "sdkconfig.release to regenerate it from defaults.")
        endif()
    endif()
endfunction()

# End of file.
