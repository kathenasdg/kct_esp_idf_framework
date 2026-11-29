#
# File: framework_tests/host_mock/test_esp_now_build_selection.cmake
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
#

cmake_minimum_required(VERSION 3.22)

# Inspect the component's actual CMake source list for native Wi-Fi,
# missing Wi-Fi drivers, Classic Bluetooth, BLE and disabled radio checks.
# A minimal IDF component registration stub records the selected sources.
get_filename_component(_root "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
set(_temp "${CMAKE_CURRENT_BINARY_DIR}/kct_esp_now_selection_test")
file(REMOVE_RECURSE "${_temp}")
file(MAKE_DIRECTORY "${_temp}/project")
file(WRITE "${_temp}/project/dummy.c" "int kct_test_dummy(void) { return 0; }\n")
file(WRITE "${_temp}/project/CMakeLists.txt" [=[
cmake_minimum_required(VERSION 3.22)
project(kct_esp_now_selection LANGUAGES C)
add_library(kct_dummy STATIC dummy.c)
set(COMPONENT_LIB kct_dummy)
function(idf_component_register)
    cmake_parse_arguments(REG "" "" "SRCS;INCLUDE_DIRS;REQUIRES;PRIV_REQUIRES"
        ${ARGN})
    string(REPLACE ";" "\n" _sources "${REG_SRCS}")
    string(REPLACE ";" "\n" _private "${REG_PRIV_REQUIRES}")
    file(WRITE "${CMAKE_BINARY_DIR}/selected_sources.txt" "${_sources}\n")
    file(WRITE "${CMAKE_BINARY_DIR}/private_dependencies.txt"
        "${_private}\n")
endfunction()
include("${KCT_FRAMEWORK_COMPONENT_CMAKE}")
]=])

foreach(_case IN ITEMS enabled disabled_wifi unsupported disabled_all
        ble_only classic_only dual_bt bt_unavailable)
    set(_bt OFF)
    set(_bt_hardware OFF)
    set(_classic OFF)
    set(_classic_hardware OFF)
    set(_ble OFF)
    set(_nimble OFF)
    if(_case STREQUAL "enabled")
        set(_wifi ON)
        set(_hardware ON)
        set(_wireless ON)
        set(_expected "src/kct_esp_microcontrollers_esp_now.c")
    elseif(_case STREQUAL "ble_only")
        set(_wifi ON)
        set(_hardware ON)
        set(_wireless ON)
        set(_bt ON)
        set(_bt_hardware ON)
        set(_nimble ON)
        set(_expected "src/kct_esp_microcontrollers_esp_now.c")
    elseif(_case STREQUAL "classic_only")
        set(_wifi ON)
        set(_hardware ON)
        set(_wireless ON)
        set(_bt ON)
        set(_bt_hardware ON)
        set(_classic ON)
        set(_classic_hardware ON)
        set(_expected "src/kct_esp_microcontrollers_esp_now.c")
    elseif(_case STREQUAL "dual_bt")
        set(_wifi ON)
        set(_hardware ON)
        set(_wireless ON)
        set(_bt ON)
        set(_bt_hardware ON)
        set(_classic ON)
        set(_classic_hardware ON)
        set(_ble ON)
        set(_expected "src/kct_esp_microcontrollers_esp_now.c")
    elseif(_case STREQUAL "bt_unavailable")
        set(_wifi ON)
        set(_hardware ON)
        set(_wireless ON)
        set(_bt ON)
        set(_bt_hardware OFF)
        set(_classic ON)
        set(_ble ON)
        set(_expected "src/kct_esp_microcontrollers_esp_now.c")
    elseif(_case STREQUAL "disabled_wifi")
        set(_wifi OFF)
        set(_hardware ON)
        set(_wireless ON)
        set(_expected "src/kct_esp_microcontrollers_esp_now_unavailable.c")
    elseif(_case STREQUAL "unsupported")
        set(_wifi ON)
        set(_hardware OFF)
        set(_wireless ON)
        set(_expected "src/kct_esp_microcontrollers_esp_now_unavailable.c")
    else()
        set(_wifi ON)
        set(_hardware ON)
        set(_wireless OFF)
        set(_expected "src/kct_esp_microcontrollers_wireless_disabled.c")
    endif()
    set(_build "${_temp}/${_case}")
    execute_process(
        COMMAND "${CMAKE_COMMAND}"
            -S "${_temp}/project" -B "${_build}"
            "-DKCT_FRAMEWORK_COMPONENT_CMAKE=${_root}/components/kct_esp_microcontrollers/CMakeLists.txt"
            "-DKCT_ENABLE_WIRELESS_CHECKS=${_wireless}"
            "-DCONFIG_ESP_WIFI_ENABLED=${_wifi}"
            "-DCONFIG_SOC_WIFI_SUPPORTED=${_hardware}"
            "-DCONFIG_BT_ENABLED=${_bt}"
            "-DCONFIG_SOC_BT_SUPPORTED=${_bt_hardware}"
            "-DCONFIG_BT_CLASSIC_ENABLED=${_classic}"
            "-DCONFIG_SOC_BT_CLASSIC_SUPPORTED=${_classic_hardware}"
            "-DCONFIG_BT_BLE_ENABLED=${_ble}"
            "-DCONFIG_BT_NIMBLE_ENABLED=${_nimble}"
        RESULT_VARIABLE _result
        OUTPUT_VARIABLE _output
        ERROR_VARIABLE _error)
    if(NOT _result EQUAL 0)
        message(FATAL_ERROR "ESP-NOW ${_case}: ${_output}\n${_error}")
    endif()
    file(STRINGS "${_build}/selected_sources.txt" _sources)
    file(STRINGS "${_build}/private_dependencies.txt" _dependencies)
    if(NOT "${_expected}" IN_LIST _sources)
        message(FATAL_ERROR "ESP-NOW ${_case}: wrong implementation")
    endif()
    if(NOT "src/kct_esp_microcontrollers_esp_now_status.c"
        IN_LIST _sources)
        message(FATAL_ERROR "ESP-NOW ${_case}: missing state descriptions")
    endif()
    set(_active "src/kct_esp_microcontrollers_esp_now.c")
    set(_unavailable
        "src/kct_esp_microcontrollers_esp_now_unavailable.c")
    set(_disabled
        "src/kct_esp_microcontrollers_wireless_disabled.c")
    foreach(_other IN ITEMS "${_active}" "${_unavailable}" "${_disabled}")
        if(NOT _other STREQUAL _expected AND _other IN_LIST _sources)
            message(FATAL_ERROR "ESP-NOW ${_case}: duplicate implementation")
        endif()
    endforeach()
    if(_wireless AND _wifi AND _hardware)
        if(NOT "esp_wifi" IN_LIST _dependencies)
            message(FATAL_ERROR "ESP-NOW: missing enabled Wi-Fi dependency")
        endif()
    elseif("esp_wifi" IN_LIST _dependencies)
        message(FATAL_ERROR "ESP-NOW ${_case}: unexpected Wi-Fi dependency")
    endif()
    # Match the selected Wi-Fi implementation to the same condition that
    # chooses the ESP-NOW driver. No unavailable configuration may link it.
    if(_wireless)
        set(_wifi_enabled OFF)
        if(_wifi AND _hardware)
            set(_wifi_enabled ON)
        endif()
        if(_wifi_enabled)
            set(_wifi_source
                "src/kct_esp_microcontrollers_wireless_wifi.c")
            set(_wifi_other
                "src/kct_esp_microcontrollers_wireless_wifi_unavailable.c")
        else()
            set(_wifi_source
                "src/kct_esp_microcontrollers_wireless_wifi_unavailable.c")
            set(_wifi_other
                "src/kct_esp_microcontrollers_wireless_wifi.c")
        endif()
        if(NOT _wifi_source IN_LIST _sources OR _wifi_other IN_LIST _sources)
            message(FATAL_ERROR "${_case}: incorrect Wi-Fi source choice")
        endif()

        # Bluetooth Classic and BLE are separate capabilities. A target
        # with one of them must not compile the other driver's query.
        set(_classic_enabled OFF)
        set(_ble_enabled OFF)
        if(_bt AND _bt_hardware)
            if(_classic AND _classic_hardware)
                set(_classic_enabled ON)
            endif()
            if(_ble OR _nimble)
                set(_ble_enabled ON)
            endif()
        endif()
        foreach(_mode IN ITEMS classic ble)
            set(_available "src/kct_esp_microcontrollers_wireless_${_mode}.c")
            set(_not_built
                "src/kct_esp_microcontrollers_wireless_${_mode}_unavailable.c")
            if(_${_mode}_enabled)
                if(NOT _available IN_LIST _sources OR _not_built IN_LIST _sources)
                    message(FATAL_ERROR "${_case}: incorrect ${_mode} driver")
                endif()
            elseif(NOT _not_built IN_LIST _sources OR _available IN_LIST _sources)
                message(FATAL_ERROR "${_case}: unexpected ${_mode} driver")
            endif()
        endforeach()
        set(_bt_common "src/kct_esp_microcontrollers_wireless_bluetooth.c")
        if(_classic_enabled OR _ble_enabled)
            if(NOT _bt_common IN_LIST _sources OR NOT "bt" IN_LIST _dependencies)
                message(FATAL_ERROR "${_case}: missing Bluetooth driver")
            endif()
        elseif(_bt_common IN_LIST _sources OR "bt" IN_LIST _dependencies)
            message(FATAL_ERROR "${_case}: unused Bluetooth dependency")
        endif()
    else()
        if("src/kct_esp_microcontrollers_wireless.c" IN_LIST _sources)
            message(FATAL_ERROR "${_case}: unexpected wireless checks")
        endif()
    endif()
endforeach()

file(REMOVE_RECURSE "${_temp}")
message(STATUS "ESP-NOW build-selection matrix passed")

# End of file.
