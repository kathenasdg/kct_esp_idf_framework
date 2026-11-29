///
/// @file main.c
///
/// @brief Minimal microcontroller hardware and memory diagnostic application.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <stdbool.h>
#include <stdio.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "kct_esp_microcontrollers.h"
#include "kct_mcu_controller_boards.h"
#include "kct_device_configuration.h"
#include "driver/gpio.h"

/// @brief Detect the running chip and enter the application loop.
void app_main(void)
{
    // Chip discovery is stateless; there is no hardware handle to deinitialise.
    kct_esp_microcontrollers_snapshot device = {0};

    esp_err_t result = kct_esp_microcontrollers_detect(&device);

    if(result != ESP_OK) {
        printf("Microcontroller detection failed: %s\n",
            esp_err_to_name(result));
        return;
    }

    char description[256] = {0};

    if(kct_esp_microcontrollers_format_diagnostic(
            &device, description, sizeof(description)) == ESP_OK) {
        printf("%s\n", description);
    }

    // Inspect ESP-NOW without starting Wi-Fi or adding any peers.
    kct_mcu_controller_boards_esp_now_snapshot esp_now = {0};
    esp_err_t esp_now_result =
        kct_mcu_controller_boards_inspect_esp_now(&esp_now);
    printf("Board ESP-NOW: %s\n",
        kct_mcu_controller_boards_describe_esp_now_support(
            esp_now.configured_support));
    printf("ESP-NOW runtime: %s (peers: %d)\n",
        kct_esp_microcontrollers_describe_esp_now(
            esp_now.runtime.state), esp_now.runtime.peer_count);
    if(esp_now_result != ESP_OK) {
        printf("ESP-NOW check error: %s\n",
            esp_err_to_name(esp_now_result));
    }

    // Report each radio without changing the Wi-Fi or Bluetooth settings.
    kct_mcu_controller_boards_wireless_report wireless = {0};
    if(kct_mcu_controller_boards_check_wifi(&wireless) == ESP_OK) {
        printf("Wi-Fi: %s; runtime: %s\n",
            kct_mcu_controller_boards_get_wireless_support_name(
                wireless.configured_support),
            kct_esp_microcontrollers_get_wireless_status_name(
                wireless.runtime.status));
    }
    if(kct_mcu_controller_boards_check_bluetooth_classic(&wireless) ==
        ESP_OK) {
        printf("Bluetooth Classic: %s; runtime: %s\n",
            kct_mcu_controller_boards_get_wireless_support_name(
                wireless.configured_support),
            kct_esp_microcontrollers_get_wireless_status_name(
                wireless.runtime.status));
    }
    if(kct_mcu_controller_boards_check_bluetooth_ble(&wireless) == ESP_OK) {
        printf("Bluetooth LE: %s; runtime: %s\n",
            kct_mcu_controller_boards_get_wireless_support_name(
                wireless.configured_support),
            kct_esp_microcontrollers_get_wireless_status_name(
                wireless.runtime.status));
    }

    // Check the declared pins for display, touch, SD card, USB and
    // configured audio. An audio-less profile must not request audio checks.
    // This is only a dry run: no GPIO is claimed or reconfigured.
    kct_device_configuration_pin_conflict conflict = {0};
    const kct_device_configuration_active_profiles *profiles =
        kct_device_configuration_get_profiles();
    const bool audio_enabled = profiles->display->audio.output_enabled ||
        profiles->display->audio.input_enabled;
    kct_device_configuration_validation_status pin_status =
        kct_device_configuration_check_active_peripherals(profiles,
            true, true, audio_enabled, &conflict);
    if(pin_status == KCT_DEVICE_CONFIGURATION_CONFLICTING_GPIO) {
        printf("GPIO %d is used by %s and %s\n", (int)conflict.gpio,
            conflict.first_owner, conflict.second_owner);
    } else if(pin_status == KCT_DEVICE_CONFIGURATION_VALID) {
        printf("No declared peripheral pin conflicts found.\n");
    } else {
        printf("Could not check peripheral pin assignments.\n");
    }

    // The real pin routing can explain a driver warning on GPIO 10.
    // Only print it in this diagnostic application, never on normal startup.
    printf("GPIO 10 routing and ownership:\n");
    gpio_dump_io_configuration(stdout, ((uint64_t)1u) << 10u);

    while(true) {
        // Your application code goes here.
        // Memory measurements can be refreshed without redetecting the chip.
        vTaskDelay(pdMS_TO_TICKS(1000u));
    }
}

// End of file.
