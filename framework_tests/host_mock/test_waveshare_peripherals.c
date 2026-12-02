///
/// @file test_waveshare_peripherals.c
///
/// @brief Verify Waveshare 4B expander, RGB setup and ES8311 ownership.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "kct_audio_controllers_es8311.h"
#include "kct_display_controllers_waveshare_4b.h"
#include "kct_device_configuration.h"

/// @brief Two mock slave devices share one caller-owned I2C bus.
struct kct_host_i2c_bus { int identity; };
struct kct_host_i2c_device {
    uint8_t registers[256];
    uint8_t address;
    bool registered;
};

/// @brief One observable recursive mutex is sufficient for serial tests.
struct kct_mock_semaphore { bool held; };

static struct kct_host_i2c_bus board_bus = {1};
static struct kct_host_i2c_device expander_device = {0};
static struct kct_host_i2c_device codec_device = {0};
static struct kct_mock_semaphore board_mutex = {0};
static uint32_t total_delay_milliseconds;
static uint32_t codec_register_writes;
static uint32_t audio_start_count;
static uint32_t audio_stop_count;
static uint32_t audio_bytes_written;
static uint32_t display_start_count;
static uint32_t display_stop_count;
static uint32_t display_light_count;
static uint32_t display_clear_count;
static bool fail_codec_register_write;

/// @brief Provide the immutable Waveshare profile with explicit codec pins.
static kct_device_configuration_profile selected_display_profile = {
    .device_model =
        KCT_DEVICE_CONFIGURATION_MODEL_WAVESHARE_ESP32_S3_TOUCH_LCD_4B,
    .device_id = "waveshare_esp32_s3_touch_lcd_4b",
    .microcontroller_chip = "ESP32-S3",
    .display_controller_name = "ST7701S",
    .display_interface = "RGB",
    .display_chip_select_gpio_number = 0,
    .display_clock_gpio_number = 2,
    .display_data_out_gpio_number = 1,
    .display_backlight_gpio_number = 4,
    .display_driver_supported = true,
    .panel_width_pixels = 480u,
    .panel_height_pixels = 480u,
    .audio = {
        .interface_name = "I2S",
        .codec_name = "ES8311",
        .output_enabled = true,
        .input_enabled = false,
        .sample_rate_hertz = 48000u,
        .bits_per_sample = 16u,
        .channels = 1u,
        .master_clock_gpio_number = 5,
        .bit_clock_gpio_number = 16,
        .word_select_gpio_number = 7,
        .data_out_gpio_number = 6,
        .amplifier_enable_gpio_number = GPIO_NUM_NC
    }
};

/// @brief Return the same typed display profile from both access functions.
const kct_device_configuration_profile *
kct_device_configuration_get_display_controller_boards_build_profile(void)
{
    return &selected_display_profile;
}

/// @brief Supply a display profile without requiring the generated MCU board.
const kct_device_configuration_active_profiles *
kct_device_configuration_get_profiles(void)
{
    static kct_device_configuration_active_profiles profiles = {0};
    profiles.display = &selected_display_profile;
    return &profiles;
}

/// @brief Allow the verified test profile to enter codec setup.
kct_device_configuration_validation_status
kct_device_configuration_check_active_peripherals(
    const kct_device_configuration_active_profiles *profiles,
    bool needs_display, bool needs_touch, bool needs_audio,
    kct_device_configuration_pin_conflict *first_error)
{
    assert(profiles != NULL && !needs_display && !needs_touch &&
        needs_audio && first_error == NULL);
    return KCT_DEVICE_CONFIGURATION_VALID;
}

/// @brief Return a single mock recursive lock for expander transactions.
SemaphoreHandle_t xSemaphoreCreateRecursiveMutex(void)
{
    assert(!board_mutex.held);
    return &board_mutex;
}

/// @brief Confirm each I2C read/write occurs beneath a held lock.
int xSemaphoreTakeRecursive(SemaphoreHandle_t semaphore,
    uint32_t ticks)
{
    assert(semaphore == &board_mutex && ticks == portMAX_DELAY);
    assert(!semaphore->held);
    semaphore->held = true;
    return pdTRUE;
}

/// @brief Release the lock after each entire read-modify-write transaction.
int xSemaphoreGiveRecursive(SemaphoreHandle_t semaphore)
{
    assert(semaphore == &board_mutex && semaphore->held);
    semaphore->held = false;
    return pdTRUE;
}

/// @brief Assert that teardown does not delete an acquired mutex.
void vSemaphoreDelete(SemaphoreHandle_t semaphore)
{
    assert(semaphore == &board_mutex && !semaphore->held);
}

/// @brief Account for the three explicit GT911 reset delays.
void vTaskDelay(uint32_t ticks)
{
    total_delay_milliseconds += ticks;
}

/// @brief Register either the IO expander or the ES8311 codec by address.
esp_err_t i2c_master_bus_add_device(i2c_master_bus_handle_t bus,
    const i2c_device_config_t *configuration,
    i2c_master_dev_handle_t *device)
{
    assert(bus == &board_bus && configuration != NULL && device != NULL);
    struct kct_host_i2c_device *selected = NULL;
    if(configuration->device_address == 0x20u) {
        selected = &expander_device;
    } else if(configuration->device_address == 0x18u) {
        selected = &codec_device;
    } else {
        return ESP_ERR_NOT_SUPPORTED;
    }
    assert(!selected->registered);
    selected->address = (uint8_t)configuration->device_address;
    selected->registered = true;
    *device = selected;
    return ESP_OK;
}

/// @brief Refuse to release an unregistered device.
esp_err_t i2c_master_bus_rm_device(i2c_master_dev_handle_t device)
{
    assert(device != NULL && device->registered);
    device->registered = false;
    return ESP_OK;
}

/// @brief Record register writes and inject a codec-startup fault once.
esp_err_t i2c_master_transmit(i2c_master_dev_handle_t device,
    const uint8_t *buffer, size_t length, int timeout_milliseconds)
{
    assert(device != NULL && device->registered && buffer != NULL &&
        length == 2u && timeout_milliseconds == 1000);
    if(device == &expander_device) {
        assert(board_mutex.held);
    } else {
        assert(device == &codec_device);
        if(fail_codec_register_write && buffer[0] == 0x09u) {
            fail_codec_register_write = false;
            return ESP_FAIL;
        }
        codec_register_writes++;
    }
    device->registers[buffer[0]] = buffer[1];
    return ESP_OK;
}

/// @brief Return the stored eight-bit expander register value.
esp_err_t i2c_master_transmit_receive(i2c_master_dev_handle_t device,
    const uint8_t *transmit, size_t transmit_length,
    uint8_t *receive, size_t receive_length, int timeout_milliseconds)
{
    assert(device == &expander_device && board_mutex.held);
    assert(transmit != NULL && transmit_length == 1u &&
        receive != NULL && receive_length == 1u && timeout_milliseconds == 1000);
    receive[0] = device->registers[transmit[0]];
    return ESP_OK;
}

/// @brief Record sound playback without allocating an actual I2S channel.
esp_err_t kct_audio_controllers_initialize(
    kct_audio_controllers *audio,
    const kct_device_configuration_audio_configuration *configuration)
{
    assert(audio != NULL && configuration != NULL);
    assert(configuration->master_clock_gpio_number == 5);
    assert(configuration->data_out_gpio_number == 6);
    audio->configuration = *configuration;
    audio->initialized = true;
    audio_start_count++;
    return ESP_OK;
}

/// @brief Verify failed codec startup also releases the I2S state.
esp_err_t kct_audio_controllers_deinitialize(kct_audio_controllers *audio)
{
    assert(audio != NULL);
    if(audio->initialized) {
        audio_stop_count++;
    }
    audio->initialized = false;
    return ESP_OK;
}

/// @brief Count the PCM bytes accepted through the typed ES8311 wrapper.
esp_err_t kct_audio_controllers_write(kct_audio_controllers *audio,
    const uint8_t *bytes, size_t size_bytes, size_t *bytes_written,
    uint32_t timeout_milliseconds)
{
    assert(audio != NULL && audio->initialized && bytes != NULL);
    assert(bytes_written != NULL && timeout_milliseconds == 1000u);
    audio_bytes_written += (uint32_t)size_bytes;
    *bytes_written = size_bytes;
    return ESP_OK;
}

/// @brief Exercise board-only display startup without an RGB peripheral.
esp_err_t kct_display_controllers_initialize(
    kct_display_controllers *display,
    const kct_display_controllers_configuration *configuration)
{
    assert(display != NULL && configuration != NULL);
    assert(configuration->serial_control_expander != NULL);
    assert(configuration->bus == KCT_DISPLAY_CONTROLLERS_BUS_RGB);
    assert(configuration->rgb != NULL);
    assert(configuration->initialization_command_count > 30u);
    display->configuration = *configuration;
    display->configuration_captured = true;
    display->initialized = true;
    display_start_count++;
    return ESP_OK;
}

/// @brief Verify a black frame is drawn before enabling the backlight.
esp_err_t kct_display_controllers_fill_rectangle(
    kct_display_controllers *display, uint16_t start_x, uint16_t start_y,
    uint16_t end_x, uint16_t end_y, uint16_t pixel_colour)
{
    assert(display != NULL && display->initialized);
    assert(start_x == 0u && start_y == 0u);
    assert(end_x == 479u && end_y == 479u && pixel_colour == 0u);
    display_clear_count++;
    return ESP_OK;
}

/// @brief Confirm the board enables the active-low backlight on success.
esp_err_t kct_display_controllers_set_backlight(
    kct_display_controllers *display, bool enabled)
{
    assert(display != NULL && display->initialized && enabled);
    assert(display_clear_count == 1u);
    display_light_count++;
    return ESP_OK;
}

/// @brief Release mock RGB state without claiming the borrowed expander.
esp_err_t kct_display_controllers_deinitialize(
    kct_display_controllers *display)
{
    assert(display != NULL);
    display->initialized = false;
    display->configuration_captured = false;
    display_stop_count++;
    return ESP_OK;
}

/// @brief Verify shared registers survive independent display/audio updates.
static void test_expander_register_ownership(
    kct_io_expanders_tca9554 *expander)
{
    expander_device.registers[KCT_IO_EXPANDERS_TCA9554_OUTPUT_REGISTER] =
        0xFFu;
    expander_device.registers[KCT_IO_EXPANDERS_TCA9554_DIRECTION_REGISTER] =
        0xFFu;
    assert(kct_io_expanders_tca9554_initialize(expander, &board_bus,
        0x20u) == ESP_OK);
    assert(kct_io_expanders_tca9554_set_level(expander, 3u, false) ==
        ESP_OK);
    assert(kct_io_expanders_tca9554_set_output(expander, 3u) == ESP_OK);
    assert(expander_device.registers[1] == 0xF7u);
    assert(expander_device.registers[3] == 0xF7u);

    // The other users change EXIO0 and GT911 EXIO5/6 independently.
    assert(kct_io_expanders_tca9554_set_level(expander, 0u, false) ==
        ESP_OK);
    assert(kct_io_expanders_tca9554_set_output(expander, 0u) == ESP_OK);
    assert(kct_io_expanders_tca9554_prepare_waveshare_gt911(expander) ==
        ESP_OK);
    assert(total_delay_milliseconds == 600u);
    assert((expander_device.registers[1] & 0x08u) == 0u);
    assert((expander_device.registers[1] & 0x01u) == 0u);
    assert((expander_device.registers[3] & 0x40u) != 0u);
    assert((expander_device.registers[3] & 0x20u) == 0u);
    assert((expander_device.registers[3] & 0x08u) == 0u);
    assert(kct_io_expanders_tca9554_set_output(expander, 8u) ==
        ESP_ERR_INVALID_ARG);
}

/// @brief Validate the exact RGB mapping and borrowed expander lifetime.
static void test_waveshare_display(kct_io_expanders_tca9554 *expander)
{
    kct_display_controllers_configuration configuration = {0};
    assert(kct_display_controllers_waveshare_4b_get_configuration(
        &configuration, expander) == ESP_OK);
    assert(configuration.rgb->data_gpio_numbers[0] == 40);
    assert(configuration.rgb->data_gpio_numbers[15] == 14);
    assert(configuration.rgb->pclk_gpio_number == 9);
    assert(configuration.rgb->hsync_gpio_number == 46);
    assert(configuration.rgb->pixel_clock_hertz == 16000000u);
    assert(configuration.serial_control_expander == expander);
    assert(configuration.backlight_active_level == 0u);
    for(size_t index = 0u; index <
        configuration.initialization_command_count; index++) {
        const kct_display_controllers_initialization_command *command =
            &configuration.initialization_commands[index];
        assert(command->data_size == 0u || command->data_bytes != NULL);
    }

    // Driver selection must reject a malformed or unrelated named profile.
    const gpio_num_t original_backlight =
        selected_display_profile.display_backlight_gpio_number;
    selected_display_profile.display_backlight_gpio_number = 5;
    assert(kct_display_controllers_waveshare_4b_get_configuration(
        &configuration, expander) == ESP_ERR_NOT_SUPPORTED);
    selected_display_profile.display_backlight_gpio_number =
        original_backlight;

    kct_display_controllers display = {0};
    assert(kct_display_controllers_waveshare_4b_initialize(
        &display, expander) == ESP_OK);
    assert(display_start_count == 1u && display_clear_count == 1u &&
        display_light_count == 1u);
    assert(kct_display_controllers_deinitialize(&display) == ESP_OK);
    assert(display_stop_count == 1u && expander->initialized);
}

/// @brief Verify codec startup, gain, streaming, shutdown and failure safety.
static void test_es8311_codec(kct_io_expanders_tca9554 *expander)
{
    kct_audio_controllers_es8311 codec = {0};
    assert(kct_audio_controllers_es8311_initialize_from_build_profile(
        &codec, &board_bus, expander) == ESP_OK);
    assert(codec.initialized && codec.amplifier_enabled);
    assert(codec_register_writes >= 20u);
    assert(codec_device.registers[0x01u] == 0x3Fu);
    assert(codec_device.registers[0x09u] == 0x0Cu);
    assert(codec_device.registers[0x0Au] == 0x0Cu);
    assert(codec_device.registers[0x32u] == 0x40u);
    assert((expander_device.registers[1] & 0x08u) != 0u);
    assert(kct_audio_controllers_es8311_set_volume(&codec, 101u) ==
        ESP_ERR_INVALID_ARG);
    assert(kct_audio_controllers_es8311_set_volume(&codec, 50u) == ESP_OK);
    const uint8_t samples[] = {0u, 0u, 0u, 0u};
    size_t bytes_written = 0u;
    assert(kct_audio_controllers_es8311_write(&codec, samples,
        sizeof(samples), &bytes_written, 1000u) == ESP_OK);
    assert(bytes_written == sizeof(samples));
    assert(audio_bytes_written == sizeof(samples));
    assert(kct_audio_controllers_es8311_deinitialize(&codec) == ESP_OK);
    assert(!codec_device.registered && !codec.amplifier_enabled);
    assert((expander_device.registers[1] & 0x08u) == 0u);
    assert(audio_start_count == audio_stop_count);

    // A failed control-bus write must not leave the speaker switched on.
    fail_codec_register_write = true;
    assert(kct_audio_controllers_es8311_initialize(&codec, &board_bus,
        expander, &selected_display_profile.audio) == ESP_FAIL);
    assert(!codec.initialized && !codec_device.registered);
    assert((expander_device.registers[1] & 0x08u) == 0u);
    assert(audio_start_count == audio_stop_count);
}

/// @brief Run all board-specific hardware interfaces against register mocks.
int main(void)
{
    kct_io_expanders_tca9554 expander = {0};
    test_expander_register_ownership(&expander);
    test_waveshare_display(&expander);
    test_es8311_codec(&expander);
    assert(kct_io_expanders_tca9554_deinitialize(&expander) == ESP_OK);
    assert(!expander_device.registered && !expander.initialized);
    return 0;
}

// End of file.
