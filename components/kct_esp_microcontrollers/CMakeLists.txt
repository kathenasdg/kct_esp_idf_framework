#
# File: CMakeLists.txt
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
#

# Full wireless checks are available by default for applications.
# Display-only applications can disable them to omit radio dependencies.
if(NOT DEFINED KCT_ENABLE_WIRELESS_CHECKS)
    set(KCT_ENABLE_WIRELESS_CHECKS ON CACHE BOOL
        "Include read-only wireless driver readiness checks")
endif()
set(_kct_sources
    "src/kct_esp_microcontrollers.c"
    "src/kct_esp_microcontrollers_memory_diagnostics.c"
    "src/kct_esp_microcontrollers_esp_now_status.c")
set(_kct_wireless_private_dependencies)
if(KCT_ENABLE_WIRELESS_CHECKS)
    # All runtime code is ordinary C. CMake selects the exact drivers and
    # unavailable implementations using ESP-IDF's configured capabilities.
    list(APPEND _kct_sources
        "src/kct_esp_microcontrollers_wireless.c")
    if(CONFIG_ESP_WIFI_ENABLED AND CONFIG_SOC_WIFI_SUPPORTED)
        list(APPEND _kct_sources
            "src/kct_esp_microcontrollers_wireless_wifi.c")
        list(APPEND _kct_wireless_private_dependencies esp_wifi)
    else()
        list(APPEND _kct_sources
            "src/kct_esp_microcontrollers_wireless_wifi_unavailable.c")
    endif()
    if(CONFIG_BT_ENABLED AND CONFIG_SOC_BT_SUPPORTED)
        if(CONFIG_BT_CLASSIC_ENABLED AND
            CONFIG_SOC_BT_CLASSIC_SUPPORTED)
            list(APPEND _kct_sources
                "src/kct_esp_microcontrollers_wireless_classic.c")
            set(_kct_bluetooth_driver_needed ON)
        else()
            list(APPEND _kct_sources
                "src/kct_esp_microcontrollers_wireless_classic_unavailable.c")
        endif()
        if(CONFIG_BT_BLE_ENABLED OR CONFIG_BT_NIMBLE_ENABLED)
            list(APPEND _kct_sources
                "src/kct_esp_microcontrollers_wireless_ble.c")
            set(_kct_bluetooth_driver_needed ON)
        else()
            list(APPEND _kct_sources
                "src/kct_esp_microcontrollers_wireless_ble_unavailable.c")
        endif()
    else()
        list(APPEND _kct_sources
            "src/kct_esp_microcontrollers_wireless_classic_unavailable.c"
            "src/kct_esp_microcontrollers_wireless_ble_unavailable.c")
    endif()
    if(_kct_bluetooth_driver_needed)
        list(APPEND _kct_sources
            "src/kct_esp_microcontrollers_wireless_bluetooth.c")
        list(APPEND _kct_wireless_private_dependencies bt)
    endif()
    # ESP-NOW driver calls are valid only when the selected target has
    # native Wi-Fi and the local Wi-Fi component is enabled. Select one
    # implementation here rather than compiling conditional C branches.
    if(CONFIG_ESP_WIFI_ENABLED AND CONFIG_SOC_WIFI_SUPPORTED)
        list(APPEND _kct_sources
            "src/kct_esp_microcontrollers_esp_now.c")
    else()
        list(APPEND _kct_sources
            "src/kct_esp_microcontrollers_esp_now_unavailable.c")
    endif()
else()
    list(APPEND _kct_sources
        "src/kct_esp_microcontrollers_wireless_disabled.c")
endif()

if(KCT_ENABLE_EXECUTION_PROFILING)
    list(APPEND _kct_sources
        "src/kct_esp_microcontrollers_performance_counter.c")
else()
    list(APPEND _kct_sources
        "src/kct_esp_microcontrollers_performance_counter_disabled.c")
endif()

# Runtime statistics are a Kconfig feature, not available in every target build.
if(CONFIG_FREERTOS_USE_TRACE_FACILITY AND CONFIG_FREERTOS_GENERATE_RUN_TIME_STATS)
    list(APPEND _kct_sources "src/kct_esp_microcontrollers_cpu_diagnostics.c")
else()
    list(APPEND _kct_sources "src/kct_esp_microcontrollers_cpu_diagnostics_disabled.c")
endif()

idf_component_register(
    SRCS ${_kct_sources}
    INCLUDE_DIRS "include"
    REQUIRES esp_common esp_driver_gpio spi_flash heap esp_hw_support
        esp_system log freertos esp_timer
    PRIV_REQUIRES ${_kct_wireless_private_dependencies}
)

target_compile_options(${COMPONENT_LIB} PRIVATE -std=gnu17 -Wall -Wextra -Werror)

# End of file.
