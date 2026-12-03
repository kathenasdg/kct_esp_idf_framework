#
# File: test_build_configuration.cmake
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
# Exercise the build-configuration CMake logic with small host-only projects.
# Check profile selection, mode switching and invalid inputs without ESP-IDF
# hardware.
#

cmake_minimum_required(VERSION 3.22)

# The complete ESP-IDF toolchain is not required to test top-level project
# configuration. A minimal project.cmake supplies the Kconfig variables that
# ESP-IDF would normally load before declaring the application project.
get_filename_component(_kct_root "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
set(_kct_temp_root "${CMAKE_CURRENT_BINARY_DIR}/kct_build_configuration_test")
file(REMOVE_RECURSE "${_kct_temp_root}")
file(MAKE_DIRECTORY "${_kct_temp_root}/fake_idf/tools/cmake")

file(WRITE "${_kct_temp_root}/fake_idf/tools/cmake/project.cmake" [=[
if(KCT_TEST_FORCE_WRONG_OPTIMISATION)
    set(CONFIG_COMPILER_OPTIMIZATION_SIZE TRUE)
    set(CONFIG_BOOTLOADER_COMPILER_OPTIMIZATION_SIZE TRUE)
elseif(KCT_BUILD_TYPE STREQUAL "debug")
    if(KCT_TEST_FORCE_WRONG_APP_OPTIMISATION)
        set(CONFIG_COMPILER_OPTIMIZATION_SIZE TRUE)
    else()
        set(CONFIG_COMPILER_OPTIMIZATION_DEBUG TRUE)
    endif()
    if(KCT_TEST_FORCE_WRONG_BOOTLOADER_OPTIMISATION)
        set(CONFIG_BOOTLOADER_COMPILER_OPTIMIZATION_SIZE TRUE)
    else()
        set(CONFIG_BOOTLOADER_COMPILER_OPTIMIZATION_DEBUG TRUE)
    endif()
elseif(KCT_BUILD_TYPE STREQUAL "release")
    set(CONFIG_COMPILER_OPTIMIZATION_PERF TRUE)
    set(CONFIG_BOOTLOADER_COMPILER_OPTIMIZATION_PERF TRUE)
endif()

# Model the managed codec component only for the application that uses it.
# The real helper must see both PRIVATE and LINK_ONLY link items.
if(CMAKE_SOURCE_DIR MATCHES "/display_and_audio_controller_test$")
    if(NOT DEFINED IDF_TARGET)
        set(IDF_TARGET esp32s3)
    endif()
    set(_codec_dir "${CMAKE_BINARY_DIR}/mock_audio_codec")
    file(WRITE "${_codec_dir}/mock_codec.c" "void mock_codec(void) {}\n")
    add_library(mock_audio_codec STATIC "${_codec_dir}/mock_codec.c")
    foreach(_suffix "${IDF_TARGET}" "${IDF_TARGET}_esp_c")
        set(_directory "${_codec_dir}/lib/${_suffix}")
        set_property(TARGET mock_audio_codec APPEND PROPERTY
            LINK_LIBRARIES "-L ${_directory}")
        set_property(TARGET mock_audio_codec APPEND PROPERTY
            INTERFACE_LINK_LIBRARIES "$<LINK_ONLY:-L ${_directory}>")
    endforeach()
    set_property(TARGET mock_audio_codec APPEND PROPERTY
        LINK_LIBRARIES mock_decoder)
    set_property(TARGET mock_audio_codec APPEND PROPERTY
        INTERFACE_LINK_LIBRARIES "$<LINK_ONLY:mock_decoder>")

    function(idf_component_get_property output component property)
        if(NOT component STREQUAL "espressif__esp_audio_codec")
            message(FATAL_ERROR "Unexpected mock component: ${component}")
        endif()
        if(property STREQUAL "COMPONENT_LIB")
            set(${output} mock_audio_codec PARENT_SCOPE)
        elseif(property STREQUAL "COMPONENT_DIR")
            set(${output} "${_codec_dir}" PARENT_SCOPE)
        else()
            message(FATAL_ERROR "Unexpected mock component property: ${property}")
        endif()
    endfunction()

    # Run after the application has called the production linker helper.
    function(kct_test_verify_codec_link_paths)
        get_target_property(_private mock_audio_codec LINK_LIBRARIES)
        get_target_property(_interface mock_audio_codec INTERFACE_LINK_LIBRARIES)
        if(NOT _private STREQUAL "mock_decoder" OR
           NOT _interface STREQUAL "$<LINK_ONLY:mock_decoder>")
            message(FATAL_ERROR "Codec link items were not preserved correctly")
        endif()
        foreach(_property LINK_DIRECTORIES INTERFACE_LINK_DIRECTORIES)
            get_target_property(_directories mock_audio_codec ${_property})
            list(REMOVE_DUPLICATES _directories)
            set(_expected "${_codec_dir}/lib/${IDF_TARGET};${_codec_dir}/lib/${IDF_TARGET}_esp_c")
            if(NOT _directories STREQUAL _expected)
                message(FATAL_ERROR "Incorrect codec ${_property}: ${_directories}")
            endif()
        endforeach()
    endfunction()
    cmake_language(DEFER CALL kct_test_verify_codec_link_paths)
endif()
]=])

# Verify the profile selector independently of the ESP-IDF toolchain.
file(WRITE "${_kct_temp_root}/profile_check.cmake" [=[
cmake_minimum_required(VERSION 3.22)
include("${KCT_TEST_ROOT}/cmake/kct_build_configuration.cmake")
if(NOT KCT_PERFORMANCE_PROFILE STREQUAL KCT_TEST_EXPECTED)
    message(FATAL_ERROR "Unexpected resource profile")
endif()
get_property(_choices CACHE KCT_PERFORMANCE_PROFILE PROPERTY STRINGS)
if(NOT _choices STREQUAL "low_memory;balanced;performance")
    message(FATAL_ERROR "Unexpected resource profile choices")
endif()
]=])
foreach(_mode IN ITEMS debug release)
    foreach(_profile IN ITEMS default low_memory balanced performance legacy)
        set(_expected "${_profile}")
        set(_profile_arg "-DKCT_PERFORMANCE_PROFILE=${_profile}")
        if(_profile STREQUAL "default")
            set(_expected balanced)
            set(_profile_arg "")
        endif()
        execute_process(
            COMMAND "${CMAKE_COMMAND}"
                "-DKCT_TEST_ROOT=${_kct_root}"
                "-DKCT_TEST_EXPECTED=${_expected}"
                "-DKCT_BUILD_TYPE=${_mode}" ${_profile_arg}
                -P "${_kct_temp_root}/profile_check.cmake"
            RESULT_VARIABLE _profile_result
            OUTPUT_QUIET ERROR_VARIABLE _profile_error)
        if(_profile STREQUAL "legacy")
            if(_profile_result EQUAL 0 OR NOT _profile_error MATCHES
               "Invalid KCT_PERFORMANCE_PROFILE")
                message(FATAL_ERROR "Removed profile was not rejected")
            endif()
        elseif(NOT _profile_result EQUAL 0)
            message(FATAL_ERROR "Profile check failed: ${_profile_error}")
        endif()
    endforeach()
endforeach()

# All example projects use the same common configuration checks.
set(_kct_cases
    cnc_shield_test
    display_controller_test
    display_and_audio_controller_test
    mcu_controller_board_test
    microcontroller_detection_test
    motor_driver_test
    motion_control_test
    lvgl_stop_button_test
    lvgl_gui_overkill
    lvgl_colorworks
    touch_controller_test
    display_touch_and_sdcard_controller_test
    sdcard_test
    usb_storage_test
)

# Every application now uses the single component discovery helper.
foreach(_kct_example IN LISTS _kct_cases)
    file(READ
        "${_kct_root}/userland_test_applications/${_kct_example}/CMakeLists.txt"
        _kct_application_cmake)
    if(NOT _kct_application_cmake MATCHES
       "cmake/kct_component_discovery.cmake")
        message(FATAL_ERROR
            "${_kct_example} must use shared framework component discovery")
    endif()
    # Every example needs concise build instructions next to its source.
    if(NOT EXISTS
       "${_kct_root}/userland_test_applications/${_kct_example}/readme_build.txt")
        message(FATAL_ERROR
            "${_kct_example} is missing its readme_build.txt")
    endif()
endforeach()
file(READ "${_kct_root}/cmake/kct_component_discovery.cmake"
    _kct_component_discovery)
if(NOT _kct_component_discovery MATCHES
   "EXTRA_COMPONENT_DIRS.*kct_framework_root.*components")
    message(FATAL_ERROR "Shared component discovery must expose components")
endif()

foreach(_kct_example IN LISTS _kct_cases)
    foreach(_kct_mode IN ITEMS debug release)
        set(_kct_build_dir "${_kct_temp_root}/${_kct_example}_${_kct_mode}")
        execute_process(
            COMMAND "${CMAKE_COMMAND}" -E env
                "IDF_PATH=${_kct_temp_root}/fake_idf"
                "${CMAKE_COMMAND}"
                -S "${_kct_root}/userland_test_applications/${_kct_example}"
                -B "${_kct_build_dir}"
                "-DKCT_BUILD_TYPE=${_kct_mode}"
            RESULT_VARIABLE _kct_result
            OUTPUT_VARIABLE _kct_output
            ERROR_VARIABLE _kct_error
        )
        if(NOT _kct_result EQUAL 0)
            message(FATAL_ERROR
                "${_kct_example} ${_kct_mode} configuration failed:\n${_kct_output}\n${_kct_error}")
        endif()

        file(READ "${_kct_build_dir}/CMakeCache.txt" _kct_cache)
        if(NOT _kct_cache MATCHES "KCT_BUILD_TYPE:STRING=${_kct_mode}")
            message(FATAL_ERROR "Build-mode cache incorrect: ${_kct_example} ${_kct_mode}")
        endif()
        foreach(_selector IN ITEMS KCT_DEVICE_CONFIGURATION_DEVICE
                KCT_MCU_CONTROLLER_BOARDS_DEVICE)
            if(NOT _kct_cache MATCHES "${_selector}:STRING=generic\n")
                message(FATAL_ERROR
                    "${_kct_example} ${_kct_mode}: ${_selector} must default to generic")
            endif()
        endforeach()
        if(NOT _kct_output MATCHES "KCT build mode: ${_kct_mode}")
            message(FATAL_ERROR "Missing build-mode diagnostic: ${_kct_example} ${_kct_mode}")
        endif()
        if(_kct_mode STREQUAL "release")
            set(_kct_expected_sdkconfig "sdkconfig.release")
        else()
            set(_kct_expected_sdkconfig "sdkconfig")
        endif()
        if(NOT _kct_output MATCHES "configuration: .*/${_kct_expected_sdkconfig}")
            message(FATAL_ERROR "Incorrect sdkconfig: ${_kct_example} ${_kct_mode}")
        endif()
    endforeach()
endforeach()

# Named hardware remains opt-in for every application. Reconfigure the
# existing Debug tree to verify that the CMake switches override defaults.
foreach(_kct_example IN LISTS _kct_cases)
    foreach(_profile IN ITEMS guition_jc4827w543c
            waveshare_esp32_s3_touch_lcd_4b generic)
        set(_kct_build_dir "${_kct_temp_root}/${_kct_example}_debug")
        execute_process(
            COMMAND "${CMAKE_COMMAND}" -E env
                "IDF_PATH=${_kct_temp_root}/fake_idf"
                "${CMAKE_COMMAND}"
                -S "${_kct_root}/userland_test_applications/${_kct_example}"
                -B "${_kct_build_dir}"
                "-DKCT_DEVICE_CONFIGURATION_DEVICE=${_profile}"
                "-DKCT_MCU_CONTROLLER_BOARDS_DEVICE=${_profile}"
            RESULT_VARIABLE _kct_result
            OUTPUT_QUIET ERROR_VARIABLE _kct_error)
        if(NOT _kct_result EQUAL 0)
            message(FATAL_ERROR
                "${_kct_example}: explicit ${_profile} failed: ${_kct_error}")
        endif()
        file(READ "${_kct_build_dir}/CMakeCache.txt" _kct_cache)
        foreach(_selector IN ITEMS KCT_DEVICE_CONFIGURATION_DEVICE
                KCT_MCU_CONTROLLER_BOARDS_DEVICE)
            if(NOT _kct_cache MATCHES "${_selector}:STRING=${_profile}\n")
                message(FATAL_ERROR
                    "${_kct_example}: ${_selector} did not select ${_profile}")
            endif()
        endforeach()
    endforeach()
endforeach()
message(STATUS "PASS: all fourteen generic defaults and explicit device switches")

# Avoid carrying an old CMake cache into the default-mode check.
# Omitting the selector on a clean build must choose Debug.
execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env "IDF_PATH=${_kct_temp_root}/fake_idf"
        "${CMAKE_COMMAND}"
        -S "${_kct_root}/userland_test_applications/microcontroller_detection_test"
        -B "${_kct_temp_root}/default"
    RESULT_VARIABLE _kct_result
    OUTPUT_VARIABLE _kct_output
    ERROR_VARIABLE _kct_error
)
if(NOT _kct_result EQUAL 0 OR
   NOT _kct_output MATCHES "KCT build mode: debug")
    message(FATAL_ERROR "Default Debug selection failed:\n${_kct_output}\n${_kct_error}")
endif()

# Reconfiguring one build tree must select the other sdkconfig path and update
# its cache. Failure is preferable to accepting an unrecognised spelling.
execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env "IDF_PATH=${_kct_temp_root}/fake_idf"
        "${CMAKE_COMMAND}"
        -S "${_kct_root}/userland_test_applications/microcontroller_detection_test"
        -B "${_kct_temp_root}/default"
        -DKCT_BUILD_TYPE=RELEASE
    RESULT_VARIABLE _kct_result
    OUTPUT_VARIABLE _kct_output
    ERROR_VARIABLE _kct_error
)
if(NOT _kct_result EQUAL 0 OR
   NOT _kct_output MATCHES "KCT build mode: release" OR
   NOT _kct_output MATCHES "configuration: .*/sdkconfig.release")
    message(FATAL_ERROR "Debug-to-Release mode change failed:\n${_kct_output}\n${_kct_error}")
endif()

foreach(_kct_invalid IN ITEMS development production missing)
    execute_process(
        COMMAND "${CMAKE_COMMAND}" -E env "IDF_PATH=${_kct_temp_root}/fake_idf"
            "${CMAKE_COMMAND}"
            -S "${_kct_root}/userland_test_applications/microcontroller_detection_test"
            -B "${_kct_temp_root}/invalid_${_kct_invalid}"
            "-DKCT_BUILD_TYPE=${_kct_invalid}"
        RESULT_VARIABLE _kct_result
        OUTPUT_VARIABLE _kct_output
        ERROR_VARIABLE _kct_error
    )
    if(_kct_result EQUAL 0 OR
       NOT _kct_error MATCHES "Invalid KCT_BUILD_TYPE")
        message(FATAL_ERROR "Invalid mode was not rejected: ${_kct_invalid}")
    endif()
endforeach()

# Each non-Debug -Og selection must be rejected at configure time, including
# a mismatch affecting only the application or only the bootloader.
foreach(_kct_bad_setting IN ITEMS both app bootloader)
    set(_kct_wrong_args "-DKCT_BUILD_TYPE=debug")
    if(_kct_bad_setting STREQUAL "both")
        list(APPEND _kct_wrong_args
            "-DKCT_TEST_FORCE_WRONG_OPTIMISATION=ON")
    elseif(_kct_bad_setting STREQUAL "app")
        list(APPEND _kct_wrong_args
            "-DKCT_TEST_FORCE_WRONG_APP_OPTIMISATION=ON")
    else()
        list(APPEND _kct_wrong_args
            "-DKCT_TEST_FORCE_WRONG_BOOTLOADER_OPTIMISATION=ON")
    endif()
    execute_process(
        COMMAND "${CMAKE_COMMAND}" -E env
            "IDF_PATH=${_kct_temp_root}/fake_idf"
            "${CMAKE_COMMAND}"
            -S "${_kct_root}/userland_test_applications/microcontroller_detection_test"
            -B "${_kct_temp_root}/debug_wrong_optimisation_${_kct_bad_setting}"
            ${_kct_wrong_args}
        RESULT_VARIABLE _kct_result
        OUTPUT_VARIABLE _kct_output
        ERROR_VARIABLE _kct_error
    )
    if(_kct_result EQUAL 0 OR
       NOT _kct_error MATCHES "KCT debug build requires" OR
       NOT _kct_error MATCHES "Missing settings")
        message(FATAL_ERROR
            "Debug ${_kct_bad_setting} mismatch was not rejected:\n"
            "${_kct_output}\n${_kct_error}")
    endif()
    if(NOT _kct_bad_setting STREQUAL "bootloader" AND
       NOT _kct_error MATCHES
           "CONFIG_COMPILER_OPTIMIZATION_DEBUG")
        message(FATAL_ERROR "Missing application diagnostic: ${_kct_error}")
    endif()
    if(NOT _kct_bad_setting STREQUAL "app" AND
       NOT _kct_error MATCHES
           "CONFIG_BOOTLOADER_COMPILER_OPTIMIZATION_DEBUG")
        message(FATAL_ERROR "Missing bootloader diagnostic: ${_kct_error}")
    endif()
endforeach()

# A stale or manually overridden optimisation choice must be rejected.
execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env "IDF_PATH=${_kct_temp_root}/fake_idf"
        "${CMAKE_COMMAND}"
        -S "${_kct_root}/userland_test_applications/microcontroller_detection_test"
        -B "${_kct_temp_root}/wrong_optimisation"
        -DKCT_BUILD_TYPE=release
        -DKCT_TEST_FORCE_WRONG_OPTIMISATION=ON
    RESULT_VARIABLE _kct_result
    OUTPUT_VARIABLE _kct_output
    ERROR_VARIABLE _kct_error
)
if(_kct_result EQUAL 0 OR
   NOT _kct_error MATCHES "KCT release build requires")
    message(FATAL_ERROR "Incorrect Release optimisation passed verification")
endif()

# The LVGL example uses the main task to draw widgets. Make sure new
# installations get its larger stack and existing sdkconfig files cannot
# silently keep the old, unsafe size. Test both Debug and Release paths.
set(_kct_lvgl_system_project
    "${_kct_root}/userland_test_applications/lvgl_stop_button_test")
file(READ "${_kct_lvgl_system_project}/sdkconfig.defaults"
    _kct_lvgl_system_stack_defaults)
if(NOT _kct_lvgl_system_stack_defaults MATCHES
   "CONFIG_ESP_MAIN_TASK_STACK_SIZE=16384")
    message(FATAL_ERROR "LVGL example must request a 16384-byte main stack")
endif()

foreach(_kct_mode IN ITEMS debug release)
    execute_process(
        COMMAND "${CMAKE_COMMAND}" -E env
            "IDF_PATH=${_kct_temp_root}/fake_idf"
            "${CMAKE_COMMAND}"
            -S "${_kct_lvgl_system_project}"
            -B "${_kct_temp_root}/lvgl_small_stack_${_kct_mode}"
            "-DKCT_BUILD_TYPE=${_kct_mode}"
            "-DCONFIG_ESP_MAIN_TASK_STACK_SIZE=4096"
        RESULT_VARIABLE _kct_result
        OUTPUT_VARIABLE _kct_output
        ERROR_VARIABLE _kct_error
    )
    if(_kct_result EQUAL 0 OR
       NOT _kct_error MATCHES "main task stack of at least")
        message(FATAL_ERROR
            "${_kct_mode}: LVGL rejected neither an undersized stack "
            "nor an old sdkconfig")
    endif()

    execute_process(
        COMMAND "${CMAKE_COMMAND}" -E env
            "IDF_PATH=${_kct_temp_root}/fake_idf"
            "${CMAKE_COMMAND}"
            -S "${_kct_lvgl_system_project}"
            -B "${_kct_temp_root}/lvgl_safe_stack_${_kct_mode}"
            "-DKCT_BUILD_TYPE=${_kct_mode}"
            "-DCONFIG_ESP_MAIN_TASK_STACK_SIZE=16384"
        RESULT_VARIABLE _kct_result
        OUTPUT_VARIABLE _kct_output
        ERROR_VARIABLE _kct_error
    )
    if(NOT _kct_result EQUAL 0)
        message(FATAL_ERROR
            "${_kct_mode}: valid LVGL stack rejected: ${_kct_error}")
    endif()
endforeach()

# The motion simulator now draws an LVGL hand and straight angle bar.
# Reject stale small-stack configurations in both build modes.
set(_kct_motion_lvgl_project
    "${_kct_root}/userland_test_applications/motion_control_test")
file(READ "${_kct_motion_lvgl_project}/sdkconfig.defaults"
    _kct_motion_lvgl_defaults)
if(NOT _kct_motion_lvgl_defaults MATCHES
   "CONFIG_ESP_MAIN_TASK_STACK_SIZE=16384")
    message(FATAL_ERROR "Motion LVGL test must request a 16384-byte stack")
endif()
foreach(_kct_mode IN ITEMS debug release)
    foreach(_kct_stack IN ITEMS 4096 16384)
        execute_process(
            COMMAND "${CMAKE_COMMAND}" -E env
                "IDF_PATH=${_kct_temp_root}/fake_idf"
                "${CMAKE_COMMAND}"
                -S "${_kct_motion_lvgl_project}"
                -B "${_kct_temp_root}/motion_stack_${_kct_mode}_${_kct_stack}"
                "-DKCT_BUILD_TYPE=${_kct_mode}"
                "-DCONFIG_ESP_MAIN_TASK_STACK_SIZE=${_kct_stack}"
            RESULT_VARIABLE _kct_result
            ERROR_VARIABLE _kct_error
        )
        if(_kct_stack LESS 16384 AND _kct_result EQUAL 0)
            message(FATAL_ERROR "Motion LVGL accepted an unsafe stack")
        endif()
        if(_kct_stack EQUAL 16384 AND NOT _kct_result EQUAL 0)
            message(FATAL_ERROR
                "Motion LVGL rejected a valid stack: ${_kct_error}")
        endif()
    endforeach()
endforeach()

# The larger GUI has more widgets and therefore reserves a bigger main
# task stack. Validate saved configurations as well as fresh builds.
set(_kct_showcase_project
    "${_kct_root}/userland_test_applications/lvgl_gui_overkill")
file(READ "${_kct_showcase_project}/sdkconfig.defaults"
    _kct_showcase_defaults)
if(NOT _kct_showcase_defaults MATCHES
   "CONFIG_ESP_MAIN_TASK_STACK_SIZE=24576")
    message(FATAL_ERROR "GUI showcase must request a 24576-byte stack")
endif()
foreach(_kct_mode IN ITEMS debug release)
    foreach(_kct_stack IN ITEMS 16384 24576)
        execute_process(
            COMMAND "${CMAKE_COMMAND}" -E env
                "IDF_PATH=${_kct_temp_root}/fake_idf"
                "${CMAKE_COMMAND}"
                -S "${_kct_showcase_project}"
                -B "${_kct_temp_root}/gui_stack_${_kct_mode}_${_kct_stack}"
                "-DKCT_BUILD_TYPE=${_kct_mode}"
                "-DCONFIG_ESP_MAIN_TASK_STACK_SIZE=${_kct_stack}"
            RESULT_VARIABLE _kct_result
            ERROR_VARIABLE _kct_error
        )
        if(_kct_stack LESS 24576 AND _kct_result EQUAL 0)
            message(FATAL_ERROR "GUI showcase accepted an unsafe stack")
        endif()
        if(_kct_stack EQUAL 24576 AND NOT _kct_result EQUAL 0)
            message(FATAL_ERROR
                "GUI showcase rejected its valid stack: ${_kct_error}")
        endif()
    endforeach()
endforeach()

# Colorworks also renders from app_main; reject stale small-stack builds.
set(_kct_colorworks_project
    "${_kct_root}/userland_test_applications/lvgl_colorworks")
file(READ "${_kct_colorworks_project}/sdkconfig.defaults"
    _kct_colorworks_defaults)
if(NOT _kct_colorworks_defaults MATCHES
   "CONFIG_ESP_MAIN_TASK_STACK_SIZE=24576")
    message(FATAL_ERROR "Colorworks must request a 24576-byte main stack")
endif()
foreach(_kct_stack IN ITEMS 16384 24576)
    execute_process(
        COMMAND "${CMAKE_COMMAND}" -E env
            "IDF_PATH=${_kct_temp_root}/fake_idf"
            "${CMAKE_COMMAND}"
            -S "${_kct_colorworks_project}"
            -B "${_kct_temp_root}/colorworks_stack_${_kct_stack}"
            "-DCONFIG_ESP_MAIN_TASK_STACK_SIZE=${_kct_stack}"
        RESULT_VARIABLE _kct_result
        ERROR_VARIABLE _kct_error
    )
    if(_kct_stack LESS 24576 AND _kct_result EQUAL 0)
        message(FATAL_ERROR "Colorworks accepted an unsafe main stack")
    endif()
    if(_kct_stack EQUAL 24576 AND NOT _kct_result EQUAL 0)
        message(FATAL_ERROR "Colorworks rejected its valid main stack")
    endif()
endforeach()

file(READ "${_kct_root}/cmake/sdkconfig.debug.defaults" _kct_debug_defaults)
file(READ "${_kct_root}/cmake/sdkconfig.release.defaults" _kct_release_defaults)
if(NOT _kct_debug_defaults MATCHES "CONFIG_COMPILER_OPTIMIZATION_DEBUG=y" OR
   NOT _kct_debug_defaults MATCHES "CONFIG_BOOTLOADER_COMPILER_OPTIMIZATION_DEBUG=y" OR
   NOT _kct_release_defaults MATCHES "CONFIG_COMPILER_OPTIMIZATION_PERF=y" OR
   NOT _kct_release_defaults MATCHES "CONFIG_BOOTLOADER_COMPILER_OPTIMIZATION_PERF=y" OR
   NOT _kct_release_defaults MATCHES "CONFIG_LOG_MAXIMUM_LEVEL_WARN=y")
    message(FATAL_ERROR "Mode-specific ESP-IDF optimiser settings are incorrect")
endif()

file(REMOVE_RECURSE "${_kct_temp_root}")
message(STATUS "PASS: all fourteen example CMake projects, mode switching and validation")

# This script should leave successful and failing CMake cases visible.
# End of file.
