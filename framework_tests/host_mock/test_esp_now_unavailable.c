///
/// @file test_esp_now_unavailable.c
///
/// @brief Check ESP-NOW status without the local ESP-IDF Wi-Fi driver.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "kct_esp_microcontrollers.h"

int main(void)
{
    kct_esp_microcontrollers_esp_now_snapshot report = {0};

    assert(kct_esp_microcontrollers_inspect_esp_now(NULL) ==
        ESP_ERR_INVALID_ARG);
    assert(kct_esp_microcontrollers_inspect_esp_now(&report) == ESP_OK);
    assert(report.state == KCT_ESP_MICROCONTROLLERS_ESP_NOW_DISABLED);
    assert(report.peer_count == 0);
    assert(report.error == ESP_OK);

    // Even in a driver-disabled build, repeated queries clear the report.
    report.peer_count = 11;
    report.error = ESP_FAIL;
    report.state = KCT_ESP_MICROCONTROLLERS_ESP_NOW_ERROR;
    assert(kct_esp_microcontrollers_inspect_esp_now(&report) == ESP_OK);
    assert(report.state == KCT_ESP_MICROCONTROLLERS_ESP_NOW_DISABLED);
    assert(report.peer_count == 0 && report.error == ESP_OK);

    // Descriptions remain identical to the Wi-Fi-enabled implementation.
    assert(strcmp(kct_esp_microcontrollers_describe_esp_now(
        KCT_ESP_MICROCONTROLLERS_ESP_NOW_DISABLED),
        "Not included in this build") == 0);
    assert(strcmp(kct_esp_microcontrollers_describe_esp_now(
        KCT_ESP_MICROCONTROLLERS_ESP_NOW_ACTIVE),
        "ESP-NOW ready") == 0);
    assert(strcmp(kct_esp_microcontrollers_describe_esp_now(
        (kct_esp_microcontrollers_esp_now_state)255), "Unknown") == 0);

    puts("ESP-NOW unavailable-build checks passed");
    return 0;
}

// End of file.
