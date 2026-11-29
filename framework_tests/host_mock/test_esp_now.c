///
/// @file test_esp_now.c
///
/// @brief Check ESP-NOW states with the local Wi-Fi driver enabled.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

// Test chip features and Wi-Fi state separately without starting radios.
// The live ESP-NOW inspector calls these small ESP-IDF substitutes.
// A separate test covers builds without local Wi-Fi driver support.

#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "kct_esp_microcontrollers.h"
#include "esp_now.h"
#include "esp_wifi.h"

static esp_chip_info_t current_chip = {
    .model = CHIP_ESP32S3,
    .features = CHIP_FEATURE_WIFI_BGN,
    .revision = 1u,
    .cores = 2u
};

/// @details Expose a selectable ESP32 feature mask without using actual chip
/// registers.
void esp_chip_info(esp_chip_info_t *information)
{
    *information = current_chip;
}

static esp_err_t mode_result = ESP_ERR_WIFI_NOT_INIT;
static esp_err_t channel_result = ESP_ERR_WIFI_NOT_STARTED;
static esp_err_t peer_result = ESP_ERR_ESPNOW_NOT_INIT;
static wifi_mode_t current_mode = WIFI_MODE_STA;
static int current_peer_count;
static int mode_calls;
static int channel_calls;
static int peer_calls;

/// @details Count enquiries and report the configured mode or a simulated Wi-Fi
/// failure.
esp_err_t esp_wifi_get_mode(wifi_mode_t *mode)
{
    mode_calls++;
    if(mode_result == ESP_OK) {
        *mode = current_mode;
    }
    return mode_result;
}

/// @details Expose the selected Wi-Fi home channel only when the simulated
/// runtime allows it.
esp_err_t esp_wifi_get_home_channel(uint8_t *primary,
    wifi_second_chan_t *second)
{
    channel_calls++;
    if(channel_result == ESP_OK) {
        *primary = 6u;
        *second = WIFI_SECOND_CHAN_NONE;
    }
    return channel_result;
}

/// @details Return a controllable peer table result so readiness is not
/// confused with hardware presence.
esp_err_t esp_now_get_peer_num(esp_now_peer_num_t *num)
{
    peer_calls++;
    if(peer_result == ESP_OK) {
        num->total_num = current_peer_count;
        num->encrypt_num = 0;
    }
    return peer_result;
}

/// @details Test initialisation and peer-read failures separately from
/// compile-time ESP-NOW support.
int main(void)
{
    // Start with bad parameters, then vary chip capabilities and
    // Wi-Fi readiness independently.
    kct_esp_microcontrollers_esp_now_snapshot report = {0};

    assert(kct_esp_microcontrollers_inspect_esp_now(NULL) ==
        ESP_ERR_INVALID_ARG);
    assert(strcmp(kct_esp_microcontrollers_describe_esp_now(
        KCT_ESP_MICROCONTROLLERS_ESP_NOW_ACTIVE), "ESP-NOW ready") == 0);
    assert(strcmp(kct_esp_microcontrollers_describe_esp_now(
        (kct_esp_microcontrollers_esp_now_state)255), "Unknown") == 0);

    // No Wi-Fi silicon means the ESP-NOW runtime cannot be ready.
    current_chip.features = 0u;
    assert(kct_esp_microcontrollers_inspect_esp_now(&report) == ESP_OK);
    assert(report.state ==
        KCT_ESP_MICROCONTROLLERS_ESP_NOW_NO_WIFI);
    assert(mode_calls == 0);

    // Wi-Fi hardware alone does not establish a ready ESP-NOW service.
    current_chip.features = CHIP_FEATURE_WIFI_BGN;
    assert(kct_esp_microcontrollers_inspect_esp_now(&report) == ESP_OK);
    assert(report.state ==
        KCT_ESP_MICROCONTROLLERS_ESP_NOW_WIFI_UNINITIALISED);
    assert(mode_calls == 1);

    mode_result = ESP_OK;
    current_mode = WIFI_MODE_NULL;
    assert(kct_esp_microcontrollers_inspect_esp_now(&report) == ESP_OK);
    assert(report.state ==
        KCT_ESP_MICROCONTROLLERS_ESP_NOW_WIFI_STOPPED);
    assert(channel_calls == 0);

    current_mode = WIFI_MODE_STA;
    assert(kct_esp_microcontrollers_inspect_esp_now(&report) == ESP_OK);
    assert(report.state ==
        KCT_ESP_MICROCONTROLLERS_ESP_NOW_WIFI_STOPPED);
    assert(report.peer_count == 0);
    assert(channel_calls == 1);

    channel_result = ESP_OK;
    assert(kct_esp_microcontrollers_inspect_esp_now(&report) == ESP_OK);
    assert(report.state ==
        KCT_ESP_MICROCONTROLLERS_ESP_NOW_UNINITIALISED);
    assert(report.peer_count == 0);
    assert(peer_calls == 1);

    peer_result = ESP_OK;
    assert(kct_esp_microcontrollers_inspect_esp_now(&report) == ESP_OK);
    assert(report.state == KCT_ESP_MICROCONTROLLERS_ESP_NOW_ACTIVE);
    assert(report.peer_count == 0);

    current_peer_count = 3;
    assert(kct_esp_microcontrollers_inspect_esp_now(&report) == ESP_OK);
    assert(report.peer_count == 3);

    peer_result = ESP_FAIL;
    assert(kct_esp_microcontrollers_inspect_esp_now(&report) == ESP_FAIL);
    assert(report.state == KCT_ESP_MICROCONTROLLERS_ESP_NOW_ERROR);
    assert(report.error == ESP_FAIL && report.peer_count == 0);

    peer_result = ESP_OK;
    channel_result = ESP_ERR_WIFI_NOT_INIT;
    assert(kct_esp_microcontrollers_inspect_esp_now(&report) == ESP_OK);
    assert(report.state ==
        KCT_ESP_MICROCONTROLLERS_ESP_NOW_WIFI_UNINITIALISED);
    assert(report.peer_count == 0);

    channel_result = ESP_ERR_INVALID_STATE;
    assert(kct_esp_microcontrollers_inspect_esp_now(&report) ==
        ESP_ERR_INVALID_STATE);
    assert(report.state == KCT_ESP_MICROCONTROLLERS_ESP_NOW_ERROR);
    assert(report.error == ESP_ERR_INVALID_STATE);

    channel_result = ESP_OK;
    mode_result = ESP_FAIL;
    assert(kct_esp_microcontrollers_inspect_esp_now(&report) == ESP_FAIL);
    assert(report.state == KCT_ESP_MICROCONTROLLERS_ESP_NOW_ERROR);
    assert(report.error == ESP_FAIL);

    puts("ESP-NOW build and runtime checks passed");
    return 0;
}

// End of file.
