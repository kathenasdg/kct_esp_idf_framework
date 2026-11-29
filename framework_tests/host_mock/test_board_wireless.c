///
/// @file test_board_wireless.c
///
/// @brief Check that the board declaration stays separate from radio state.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

// Use distinct counters for Wi-Fi, Classic Bluetooth and BLE probes.
// Unsupported board features must not trigger an unnecessary radio enquiry.
// Wi-Fi, classic Bluetooth and BLE are reported independently. Each stub
// counts enquiries so a disabled board feature cannot accidentally start or
// query an unrelated radio in the public board reporting path.

#include <assert.h>
#include <string.h>

#include "kct_mcu_controller_boards.h"

static kct_device_configuration_mcu_controller_boards_build_configuration
    selected_profile = {0};
static bool profile_available = true;
static esp_err_t check_result = ESP_OK;
static int wifi_checks;
static int classic_checks;
static int ble_checks;

/// @details Separate absent configuration from feature policy and runtime radio
/// state.
const kct_device_configuration_mcu_controller_boards_build_configuration
    *kct_device_configuration_get_mcu_controller_boards_build_profile(void)
{
    return profile_available ? &selected_profile : NULL;
}

/// @details Populate one positive runtime result shared by the three
/// independent radio stubs.
static esp_err_t fill_state(
    kct_esp_microcontrollers_wireless_information *state)
{
    state->included_in_build = true;
    state->chip_has_hardware = true;
    state->status = KCT_ESP_MICROCONTROLLERS_WIRELESS_CONTROLLER_ENABLED;
    return check_result;
}

/// @details Increment only the Wi-Fi enquiry counter to detect unnecessary side
/// effects.
esp_err_t kct_esp_microcontrollers_check_wifi(
    kct_esp_microcontrollers_wireless_information *state)
{
    ++wifi_checks;
    return fill_state(state);
}

/// @details Count classic Bluetooth queries without touching Wi-Fi or BLE
/// counters.
esp_err_t kct_esp_microcontrollers_check_bluetooth_classic(
    kct_esp_microcontrollers_wireless_information *state)
{
    ++classic_checks;
    return fill_state(state);
}

/// @details Count low-energy Bluetooth queries independently of classic
/// Bluetooth.
esp_err_t kct_esp_microcontrollers_check_bluetooth_ble(
    kct_esp_microcontrollers_wireless_information *state)
{
    ++ble_checks;
    return fill_state(state);
}

/// @details Exercise radio support policy separately from the state returned by
/// a selected runtime driver.
int main(void)
{
    // Check each radio independently so a board profile never causes
    // an unrelated Wi-Fi or Bluetooth probe to run.
    kct_mcu_controller_boards_wireless_report report = {0};
    assert(kct_mcu_controller_boards_check_wifi(NULL) == ESP_ERR_INVALID_ARG);
    assert(kct_mcu_controller_boards_check_bluetooth_classic(NULL) ==
        ESP_ERR_INVALID_ARG);
    assert(kct_mcu_controller_boards_check_bluetooth_ble(NULL) ==
        ESP_ERR_INVALID_ARG);
    // Reject unknown board wiring before touching any radio check stub.
    profile_available = false;
    assert(kct_mcu_controller_boards_check_wifi(&report) ==
        ESP_ERR_INVALID_STATE);
    assert(wifi_checks == 0);
    profile_available = true;

    selected_profile.wifi_support =
        KCT_MCU_CONTROLLER_BOARDS_WIRELESS_SUPPORTED;
    selected_profile.bluetooth_classic_support =
        KCT_MCU_CONTROLLER_BOARDS_WIRELESS_NOT_SUPPORTED;
    selected_profile.bluetooth_ble_support =
        KCT_MCU_CONTROLLER_BOARDS_WIRELESS_AUTO;
    assert(kct_mcu_controller_boards_check_wifi(&report) == ESP_OK);
    assert(report.configured_support ==
        KCT_MCU_CONTROLLER_BOARDS_WIRELESS_SUPPORTED);
    assert(report.runtime.status ==
        KCT_ESP_MICROCONTROLLERS_WIRELESS_CONTROLLER_ENABLED);
    assert(kct_mcu_controller_boards_check_bluetooth_classic(&report) ==
        ESP_OK);
    assert(report.configured_support ==
        KCT_MCU_CONTROLLER_BOARDS_WIRELESS_NOT_SUPPORTED);
    // Even a not-supported board declaration does not falsify runtime state.
    assert(report.runtime.chip_has_hardware);
    assert(kct_mcu_controller_boards_check_bluetooth_ble(&report) == ESP_OK);
    assert(report.configured_support ==
        KCT_MCU_CONTROLLER_BOARDS_WIRELESS_AUTO);
    assert(wifi_checks == 1 && classic_checks == 1 && ble_checks == 1);

    check_result = ESP_FAIL;
    assert(kct_mcu_controller_boards_check_wifi(&report) == ESP_FAIL);
    assert(report.configured_support ==
        KCT_MCU_CONTROLLER_BOARDS_WIRELESS_SUPPORTED);
    assert(strcmp(kct_mcu_controller_boards_get_wireless_support_name(
        KCT_MCU_CONTROLLER_BOARDS_WIRELESS_NOT_SUPPORTED),
        "Not supported by board") == 0);
    return 0;
}

// End of file.
