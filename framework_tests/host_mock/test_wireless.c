///
/// @file test_wireless.c
///
/// @brief Test build-selected Wi-Fi, Classic Bluetooth and BLE reports.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

// All build variants use this one test: the runner links the matching
// implementation files and supplies the expected capabilities as arguments.
// No test branches depend on preprocessor configuration symbols.

#include <assert.h>
#include <stdbool.h>
#include <string.h>

#include "esp_bt.h"
#include "esp_wifi.h"
#include "kct_esp_microcontrollers.h"

static uint32_t available_features = CHIP_FEATURE_WIFI_BGN |
    CHIP_FEATURE_BT | CHIP_FEATURE_BLE;
static esp_err_t wifi_mode_result = ESP_ERR_WIFI_NOT_INIT;
static esp_err_t wifi_channel_result = ESP_ERR_WIFI_NOT_STARTED;
static wifi_mode_t selected_mode = WIFI_MODE_STA;
static esp_bt_controller_status_t bluetooth_state =
    ESP_BT_CONTROLLER_STATUS_IDLE;

/// @brief Advertise the same test-chip features in all build combinations.
void esp_chip_info(esp_chip_info_t *chip)
{
    memset(chip, 0, sizeof(*chip));
    chip->features = available_features;
}

/// @brief Query the simulated Wi-Fi mode without changing radio state.
esp_err_t esp_wifi_get_mode(wifi_mode_t *mode)
{
    if(wifi_mode_result == ESP_OK) {
        *mode = selected_mode;
    }
    return wifi_mode_result;
}

/// @brief Return the simulated home channel if the driver was started.
esp_err_t esp_wifi_get_home_channel(uint8_t *channel,
    wifi_second_chan_t *secondary)
{
    *channel = 1u;
    *secondary = WIFI_SECOND_CHAN_NONE;
    return wifi_channel_result;
}

/// @brief Return the selected Bluetooth controller state without starting it.
esp_bt_controller_status_t esp_bt_controller_get_status(void)
{
    return bluetooth_state;
}

/// @brief Check driver inclusion against a specific CMake-selected variant.
static void check_availability(bool included,
    kct_esp_microcontrollers_wireless_information *state)
{
    assert(state->included_in_build == included);
    assert(state->chip_has_hardware);
    assert(state->status == (included ?
        KCT_ESP_MICROCONTROLLERS_WIRELESS_NOT_INITIALISED :
        KCT_ESP_MICROCONTROLLERS_WIRELESS_NOT_BUILT));
}

/// @brief Exercise available and unavailable drivers with the same tests.
/// @param argv Expected Wi-Fi, Classic and BLE inclusion: three 0/1 values.
int main(int argc, char **argv)
{
    assert(argc == 4);
    const bool has_wifi = strcmp(argv[1], "1") == 0;
    const bool has_classic = strcmp(argv[2], "1") == 0;
    const bool has_ble = strcmp(argv[3], "1") == 0;
    kct_esp_microcontrollers_wireless_information state = {0};

    assert(kct_esp_microcontrollers_check_wifi(NULL) == ESP_ERR_INVALID_ARG);
    assert(kct_esp_microcontrollers_check_bluetooth_ble(NULL) ==
        ESP_ERR_INVALID_ARG);
    assert(kct_esp_microcontrollers_check_bluetooth_classic(NULL) ==
        ESP_ERR_INVALID_ARG);

    assert(kct_esp_microcontrollers_check_wifi(&state) == ESP_OK);
    check_availability(has_wifi, &state);
    if(has_wifi) {
        // Mode discovery alone does not mean that Wi-Fi has started.
        wifi_mode_result = ESP_OK;
        selected_mode = WIFI_MODE_NULL;
        assert(kct_esp_microcontrollers_check_wifi(&state) == ESP_OK);
        assert(state.status ==
            KCT_ESP_MICROCONTROLLERS_WIRELESS_NOT_STARTED);
        selected_mode = WIFI_MODE_STA;
        assert(kct_esp_microcontrollers_check_wifi(&state) == ESP_OK);
        assert(state.status ==
            KCT_ESP_MICROCONTROLLERS_WIRELESS_NOT_STARTED);
        wifi_channel_result = ESP_OK;
        assert(kct_esp_microcontrollers_check_wifi(&state) == ESP_OK);
        assert(state.status ==
            KCT_ESP_MICROCONTROLLERS_WIRELESS_CONTROLLER_ENABLED);
        wifi_channel_result = ESP_FAIL;
        assert(kct_esp_microcontrollers_check_wifi(&state) == ESP_FAIL);
        assert(state.check_error == ESP_FAIL);
        assert(state.status ==
            KCT_ESP_MICROCONTROLLERS_WIRELESS_CHECK_FAILED);
        wifi_mode_result = ESP_ERR_WIFI_NOT_INIT;
        wifi_channel_result = ESP_ERR_WIFI_NOT_STARTED;
    }

    assert(kct_esp_microcontrollers_check_bluetooth_ble(&state) == ESP_OK);
    check_availability(has_ble, &state);
    bluetooth_state = ESP_BT_CONTROLLER_STATUS_INITED;
    assert(kct_esp_microcontrollers_check_bluetooth_ble(&state) == ESP_OK);
    if(has_ble) {
        assert(state.status ==
            KCT_ESP_MICROCONTROLLERS_WIRELESS_NOT_STARTED);
    } else {
        assert(state.status == KCT_ESP_MICROCONTROLLERS_WIRELESS_NOT_BUILT);
    }
    bluetooth_state = ESP_BT_CONTROLLER_STATUS_ENABLED;
    assert(kct_esp_microcontrollers_check_bluetooth_ble(&state) == ESP_OK);
    if(has_ble) {
        assert(state.status ==
            KCT_ESP_MICROCONTROLLERS_WIRELESS_CONTROLLER_ENABLED);
    }

    assert(kct_esp_microcontrollers_check_bluetooth_classic(&state) ==
        ESP_OK);
    assert(state.included_in_build == has_classic);
    assert(state.chip_has_hardware);
    assert(state.status == (has_classic ?
        KCT_ESP_MICROCONTROLLERS_WIRELESS_CONTROLLER_ENABLED :
        KCT_ESP_MICROCONTROLLERS_WIRELESS_NOT_BUILT));

    // Runtime hardware detection is independent of compile-time selection.
    available_features = 0u;
    assert(kct_esp_microcontrollers_check_wifi(&state) == ESP_OK);
    assert(!state.chip_has_hardware);
    assert(state.status == (has_wifi ?
        KCT_ESP_MICROCONTROLLERS_WIRELESS_NO_HARDWARE :
        KCT_ESP_MICROCONTROLLERS_WIRELESS_NOT_BUILT));
    assert(kct_esp_microcontrollers_check_bluetooth_ble(&state) == ESP_OK);
    assert(!state.chip_has_hardware);
    assert(state.status == (has_ble ?
        KCT_ESP_MICROCONTROLLERS_WIRELESS_NO_HARDWARE :
        KCT_ESP_MICROCONTROLLERS_WIRELESS_NOT_BUILT));
    assert(kct_esp_microcontrollers_check_bluetooth_classic(&state) ==
        ESP_OK);
    assert(!state.chip_has_hardware);
    assert(state.status == (has_classic ?
        KCT_ESP_MICROCONTROLLERS_WIRELESS_NO_HARDWARE :
        KCT_ESP_MICROCONTROLLERS_WIRELESS_NOT_BUILT));

    assert(strcmp(kct_esp_microcontrollers_get_wireless_status_name(
        KCT_ESP_MICROCONTROLLERS_WIRELESS_CONTROLLER_ENABLED),
        "Radio controller enabled") == 0);
    return 0;
}

// End of file.
