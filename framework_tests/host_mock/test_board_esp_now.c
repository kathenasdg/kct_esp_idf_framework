///
/// @file test_board_esp_now.c
///
/// @brief Check that board support and driver readiness remain separate.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

// Keep declared board ESP-NOW support separate from runtime radio discovery.
// The mock counts expensive runtime enquiries to catch unwanted calls.
// This fixture separates a board declaring ESP-NOW capability from a runtime
// ESP-NOW enquiry. Call counts prove that an absent or unsupported board does
// not trigger runtime calls that cannot succeed.

#include <assert.h>
#include <string.h>

#include "kct_mcu_controller_boards.h"

static kct_device_configuration_mcu_controller_boards_build_configuration
    selected_profile = {0};
static bool profile_available = true;
static int runtime_checks;
static esp_err_t runtime_result = ESP_OK;

/// @details Return NULL when no board has been selected so missing-profile
/// reporting can be checked.
const kct_device_configuration_mcu_controller_boards_build_configuration
    *kct_device_configuration_get_mcu_controller_boards_build_profile(void)
{
    return profile_available ? &selected_profile : NULL;
}

/// @details Count actual runtime inspections and return peer information or an
/// injected check error.
esp_err_t kct_esp_microcontrollers_inspect_esp_now(
    kct_esp_microcontrollers_esp_now_snapshot *information)
{
    runtime_checks++;
    information->state = KCT_ESP_MICROCONTROLLERS_ESP_NOW_ACTIVE;
    information->peer_count = 2;
    if(runtime_result != ESP_OK) {
        information->state = KCT_ESP_MICROCONTROLLERS_ESP_NOW_ERROR;
        information->error = runtime_result;
    }
    return runtime_result;
}

/// @details Unsupported policy values should be resolved before any runtime
/// ESP-NOW enquiry.
int main(void)
{
    // The report should reject invalid callers before querying runtime
    // state, then respect automatic, supported and disabled policy settings.
    kct_mcu_controller_boards_esp_now_snapshot report = {0};
    assert(kct_mcu_controller_boards_inspect_esp_now(NULL) ==
        ESP_ERR_INVALID_ARG);
    assert(runtime_checks == 0);

    // An absent generated board profile must stop the runtime probe.
    profile_available = false;
    assert(kct_mcu_controller_boards_inspect_esp_now(&report) ==
        ESP_ERR_INVALID_STATE);
    assert(runtime_checks == 0);
    profile_available = true;

    selected_profile.esp_now_support =
        KCT_MCU_CONTROLLER_BOARDS_ESP_NOW_AUTO;
    assert(kct_mcu_controller_boards_inspect_esp_now(&report) == ESP_OK);
    assert(report.configured_support ==
        KCT_MCU_CONTROLLER_BOARDS_ESP_NOW_AUTO);
    assert(report.runtime.state == KCT_ESP_MICROCONTROLLERS_ESP_NOW_ACTIVE);
    assert(report.runtime.peer_count == 2);
    assert(runtime_checks == 1);

    selected_profile.esp_now_support =
        KCT_MCU_CONTROLLER_BOARDS_ESP_NOW_SUPPORTED;
    assert(kct_mcu_controller_boards_inspect_esp_now(&report) == ESP_OK);
    assert(report.configured_support ==
        KCT_MCU_CONTROLLER_BOARDS_ESP_NOW_SUPPORTED);
    assert(report.runtime.peer_count == 2);

    // A board declaration must not hide actual driver information.
    selected_profile.esp_now_support =
        KCT_MCU_CONTROLLER_BOARDS_ESP_NOW_NOT_SUPPORTED;
    assert(kct_mcu_controller_boards_inspect_esp_now(&report) == ESP_OK);
    assert(report.configured_support ==
        KCT_MCU_CONTROLLER_BOARDS_ESP_NOW_NOT_SUPPORTED);
    assert(report.runtime.state == KCT_ESP_MICROCONTROLLERS_ESP_NOW_ACTIVE);

    runtime_result = ESP_FAIL;
    assert(kct_mcu_controller_boards_inspect_esp_now(&report) == ESP_FAIL);
    assert(report.configured_support ==
        KCT_MCU_CONTROLLER_BOARDS_ESP_NOW_NOT_SUPPORTED);
    assert(report.runtime.error == ESP_FAIL);

    assert(strcmp(kct_mcu_controller_boards_describe_esp_now_support(
        KCT_MCU_CONTROLLER_BOARDS_ESP_NOW_AUTO),
        "Check the running chip") == 0);
    assert(strcmp(kct_mcu_controller_boards_describe_esp_now_support(
        KCT_MCU_CONTROLLER_BOARDS_ESP_NOW_SUPPORTED),
        "Supported by board") == 0);
    assert(strcmp(kct_mcu_controller_boards_describe_esp_now_support(
        KCT_MCU_CONTROLLER_BOARDS_ESP_NOW_NOT_SUPPORTED),
        "Not supported by board") == 0);
    assert(strcmp(kct_mcu_controller_boards_describe_esp_now_support(
        (kct_mcu_controller_boards_esp_now_support)255),
        "Unknown") == 0);
    return 0;
}

// End of file.
