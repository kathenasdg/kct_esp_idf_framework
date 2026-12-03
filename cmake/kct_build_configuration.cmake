#
# File: kct_build_configuration.cmake
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
#

# Include this file from the top-level CMakeLists.txt of an ESP-IDF project,
# before including ESP-IDF's project.cmake. This keeps compiler optimisation
# under ESP-IDF Kconfig control rather than applying conflicting -O options
# to individual KCT components.

# Components use these cache options for source selection and generated C
# resource constants. No KCT compile definitions are needed.
# SDKCONFIG_DEFAULTS, IDF_TARGET and IDF_CCACHE_ENABLE remain ESP-IDF inputs.

include_guard(DIRECTORY)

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

# Resource budgets are independent of ESP-IDF compiler optimisation.
set(KCT_PERFORMANCE_PROFILE "balanced" CACHE STRING
    "Resource policy: low_memory, balanced (default), performance")
set_property(CACHE KCT_PERFORMANCE_PROFILE PROPERTY STRINGS
    low_memory balanced performance)
set(_kct_profiles low_memory balanced performance)
if(NOT KCT_PERFORMANCE_PROFILE IN_LIST _kct_profiles)
    message(FATAL_ERROR
        "Invalid KCT_PERFORMANCE_PROFILE='${KCT_PERFORMANCE_PROFILE}'. "
        "Choose low_memory, balanced or performance.")
endif()

# Display and runtime feature options.
set(KCT_DISPLAY_BACKENDS "all" CACHE STRING
    "Display backends: all, qspi, spi, rgb or software_spi")
set_property(CACHE KCT_DISPLAY_BACKENDS PROPERTY STRINGS
    all qspi spi rgb software_spi)
set(_kct_display_choices all qspi spi rgb software_spi)
if(NOT KCT_DISPLAY_BACKENDS IN_LIST _kct_display_choices)
    message(FATAL_ERROR "Invalid KCT_DISPLAY_BACKENDS='${KCT_DISPLAY_BACKENDS}'. Choose ${_kct_display_choices}.")
endif()

option(KCT_DISPLAY_NATIVE_ASYNC "Enable native SPI/QSPI asynchronous transfer" OFF)
set(KCT_QSPI_BUFFER_COUNT "2" CACHE STRING "Persistent QSPI buffers: 1 or 2")
set_property(CACHE KCT_QSPI_BUFFER_COUNT PROPERTY STRINGS 1 2)
if(NOT KCT_QSPI_BUFFER_COUNT MATCHES "^[12]$")
    message(FATAL_ERROR "KCT_QSPI_BUFFER_COUNT must be 1 or 2")
endif()
option(KCT_LVGL_ASYNC_FLUSH "Enable serial LVGL asynchronous flushing" OFF)
option(KCT_ENABLE_WIRELESS_CHECKS "Include read-only wireless driver readiness checks" ON)
option(KCT_ENABLE_EXECUTION_PROFILING "Enable optional timing functions" OFF)

# Default to unspecified hardware; named profiles require explicit selection.
set(KCT_DEVICE_CONFIGURATION_DEVICE "generic" CACHE STRING
    "Display-controller YAML profile")
set_property(CACHE KCT_DEVICE_CONFIGURATION_DEVICE PROPERTY STRINGS
    generic guition_jc4827w543c waveshare_esp32_s3_touch_lcd_4b)
set(KCT_MCU_CONTROLLER_BOARDS_DEVICE "generic" CACHE STRING
    "MCU controller-board YAML profile")
set_property(CACHE KCT_MCU_CONTROLLER_BOARDS_DEVICE PROPERTY STRINGS
    generic espduino_s3 keyestudio_esp32_s3_pro guition_jc4827w543c
    waveshare_esp32_s3_touch_lcd_4b)

# Validate actual YAML files rather than hard-code an exclusive list: custom
# profiles remain supported. Keep the existing integrated-board pairing rule.
set(_kct_device_root "${CMAKE_CURRENT_LIST_DIR}/../components/kct_device_configuration")
set(_kct_display_controller_boards_yaml
    "${_kct_device_root}/devices/display_controllers/${KCT_DEVICE_CONFIGURATION_DEVICE}.yaml")
set(_kct_mcu_controller_boards_yaml
    "${_kct_device_root}/devices/mcu_controller_boards/${KCT_MCU_CONTROLLER_BOARDS_DEVICE}.yaml")
if(NOT EXISTS "${_kct_display_controller_boards_yaml}")
    message(FATAL_ERROR "Unknown KCT_DEVICE_CONFIGURATION_DEVICE='${KCT_DEVICE_CONFIGURATION_DEVICE}'")
endif()
if(NOT EXISTS "${_kct_mcu_controller_boards_yaml}")
    message(FATAL_ERROR "Unknown KCT_MCU_CONTROLLER_BOARDS_DEVICE='${KCT_MCU_CONTROLLER_BOARDS_DEVICE}'")
endif()
include("${_kct_device_root}/tools/kct_device_configuration_profile_pair_check.cmake")

# Native compiler override. Do not set an empty cache entry before searching;
# find_program would treat that entry as a completed search. Missing compiler
# remains fatal only when the YAML-generating component is actually required.
if(NOT KCT_DEVICE_CONFIGURATION_HOST_CC)
    unset(KCT_DEVICE_CONFIGURATION_HOST_CC CACHE)
    find_program(KCT_DEVICE_CONFIGURATION_HOST_CC NAMES cc gcc clang
        DOC "Native C compiler for KCT YAML generators"
        NO_CMAKE_FIND_ROOT_PATH)
endif()

# Application-specific option; consumed only by the audio demonstration.
set(KCT_AUDIO_WRITER_STACK_BYTES "4096" CACHE STRING
    "PCM writer task stack bytes; verify target stack watermark")
if(NOT KCT_AUDIO_WRITER_STACK_BYTES MATCHES "^[0-9]+$" OR
   KCT_AUDIO_WRITER_STACK_BYTES LESS 4096)
    message(FATAL_ERROR "PCM writer stack must be at least 4096 bytes")
endif()

# Optional worker affinity; keep the SMP scheduler's existing default unless selected.
foreach(_kct_worker IN ITEMS LVGL_FLUSH AUDIO_WRITER MOTION_WORKER)
    set(KCT_${_kct_worker}_TASK_CORE "any" CACHE STRING "Worker core: any, 0 or 1")
    set_property(CACHE KCT_${_kct_worker}_TASK_CORE PROPERTY STRINGS any 0 1)
    if(NOT KCT_${_kct_worker}_TASK_CORE MATCHES "^(any|0|1)$")
        message(FATAL_ERROR "KCT_${_kct_worker}_TASK_CORE must be any, 0 or 1")
    endif()
endforeach()

# Resource summary mirrors the generated enum constants.
# Component-specific source selection remains in their CMakeLists.txt.
if(KCT_PERFORMANCE_PROFILE STREQUAL "low_memory")
    set(_kct_chunk 512)
    set(_kct_spi_reuse OFF)
    set(_kct_lvgl_bytes 8192)
    set(_kct_lvgl_placement PSRAM)
    set(_kct_motion_queue 2)
elseif(KCT_PERFORMANCE_PROFILE STREQUAL "balanced")
    set(_kct_chunk 2048)
    set(_kct_spi_reuse ON)
    set(_kct_lvgl_bytes 16384)
    set(_kct_lvgl_placement PSRAM)
    set(_kct_motion_queue 4)
else()
    set(_kct_chunk 8192)
    set(_kct_spi_reuse ON)
    set(_kct_lvgl_bytes 32768)
    set(_kct_lvgl_placement internal)
    set(_kct_motion_queue 8)
endif()
math(EXPR _kct_qspi_bytes "${_kct_chunk} * ${KCT_QSPI_BUFFER_COUNT}")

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

message(STATUS "KCT configuration summary:")
foreach(_kct_option IN ITEMS
    KCT_BUILD_TYPE KCT_PERFORMANCE_PROFILE KCT_DISPLAY_BACKENDS
    KCT_DISPLAY_NATIVE_ASYNC KCT_QSPI_BUFFER_COUNT KCT_LVGL_ASYNC_FLUSH
    KCT_ENABLE_WIRELESS_CHECKS KCT_ENABLE_EXECUTION_PROFILING
    KCT_DEVICE_CONFIGURATION_DEVICE KCT_MCU_CONTROLLER_BOARDS_DEVICE
    KCT_DEVICE_CONFIGURATION_HOST_CC KCT_AUDIO_WRITER_STACK_BYTES
    KCT_LVGL_FLUSH_TASK_CORE KCT_AUDIO_WRITER_TASK_CORE KCT_MOTION_WORKER_TASK_CORE)
    message(STATUS "  ${_kct_option}=${${_kct_option}}")
endforeach()
message(STATUS "  SPI/QSPI chunk target: ${_kct_chunk} bytes")
message(STATUS "  Persistent SPI storage: ${_kct_spi_reuse}")
message(STATUS "  QSPI payload storage target: ${_kct_qspi_bytes} bytes")
message(STATUS "  Serial LVGL buffer target: ${_kct_lvgl_bytes} bytes (${_kct_lvgl_placement} first)")
message(STATUS "  Motion queue capacity: ${_kct_motion_queue}")
message(STATUS "  RGB rendering: mandatory direct, single native framebuffer, no fallback")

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
