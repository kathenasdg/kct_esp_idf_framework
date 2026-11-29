///
/// @file test_cst_touch.c
///
/// @brief Simulated CST816S and CST9220 I2C frames, firmware modes and reset
/// timing.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

// Use synthetic touch-controller register replies and GPIO timing logs. Both
// firmware layouts and touch-release reports are checked without real I2C
// hardware.
// The CST816S and CST9220 tests use a shared fake I2C bus but different
// addressing and contact-report layouts. Explicit acknowledgements, malformed
// frames, releases and reset pulse records protect controller-specific code.

#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "driver/gpio.h"

#include "kct_device_configuration_display_controllers.h"
#include "kct_touch_controllers.h"

/// @brief Minimal caller-owned I2C handles required by the ESP-IDF mock API.
struct kct_host_i2c_bus { int placeholder; };
struct kct_host_i2c_device { int placeholder; };
static struct kct_host_i2c_bus bus;
static struct kct_host_i2c_device i2c_device;

/// @brief Mutable generated-profile stand-in for testing name/address mappings.
static kct_device_configuration_profile profile = {
    .touch_runtime_supported = true,
    .touch_interface = "I2C",
    .touch_controller_name = "CST816S",
    .touch_selection = KCT_DEVICE_CONFIGURATION_TOUCH_SELECTION_CST816S,
    .touch_i2c_address = 0x15,
    .touch_i2c_data_gpio_number = 8,
    .touch_i2c_clock_gpio_number = 9,
    .touch_i2c_clock_frequency_hertz = 400000u,
    .panel_width_pixels = 320u,
    .panel_height_pixels = 240u
};

/// @brief Return a deliberately adjustable display/touch hardware profile.
/// @details Feed the current mutable touch profile to the real configuration
/// reader.
const kct_device_configuration_profile
    *kct_device_configuration_get_display_controller_boards_build_profile(void)
{
    return &profile;
}

/// @brief Simulated report registers and injection points for I2C failures.
static uint8_t cst816s_data[6];
static uint8_t cst9220_data[15];
static uint16_t simulated_project = 0x6854u;
static bool wrong_chip_id;
// The read and report-acknowledgement failure cases are independent.
static bool fail_i2c_read;
static bool fail_ack;
static unsigned ack_count;
static unsigned enter_report_mode_count;
static unsigned enter_normal_mode_count;
static unsigned report_read_count;

/// @brief I2C discovery is constrained to the two controller addresses.
/// @details Only recognise the configured CST816S and CST9220 addresses.
esp_err_t i2c_master_probe(i2c_master_bus_handle_t handle, uint16_t address,
    int timeout __attribute__((unused)))
{
    return handle == &bus && (address == 0x15u || address == 0x5Au)
        ? ESP_OK : ESP_ERR_NOT_FOUND;
}

/// @brief Provide the same caller-owned I2C device handle to both controllers.
/// @details Reject unexpected addresses and provide a stable mock device for
/// subsequent register I/O.
esp_err_t i2c_master_bus_add_device(i2c_master_bus_handle_t handle,
    const i2c_device_config_t *config, i2c_master_dev_handle_t *device_handle)
{
    if(handle != &bus || config == NULL || device_handle == NULL ||
       (config->device_address != 0x15u && config->device_address != 0x5Au)) {
        return ESP_ERR_INVALID_ARG;
    }
    *device_handle = &i2c_device;
    return ESP_OK;
}

/// @brief Release a test-owned I2C device without affecting the touch object.
/// @details Reject unrecognised handles rather than silently releasing another
/// device.
esp_err_t i2c_master_bus_rm_device(i2c_master_dev_handle_t handle)
{
    return handle == &i2c_device ? ESP_OK : ESP_ERR_INVALID_ARG;
}

/// @brief Model the D101/D109 commands and the D000 report acknowledgement.
/// @details Record controller commands and report acknowledgement without
/// touching a bus.
esp_err_t i2c_master_transmit(i2c_master_dev_handle_t handle,
    const uint8_t *bytes, size_t size, int timeout __attribute__((unused)))
{
    if(handle != &i2c_device || bytes == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if(size == 2u && bytes[0] == 0xD1u && bytes[1] == 0x01u) {
        ++enter_report_mode_count;
        return ESP_OK;
    }
    if(size == 2u && bytes[0] == 0xD1u && bytes[1] == 0x09u) {
        ++enter_normal_mode_count;
        return ESP_OK;
    }
    if(size == 3u && bytes[0] == 0xD0u && bytes[1] == 0x00u && bytes[2] ==
        0xABu) {
        ++ack_count;
        return fail_ack ? ESP_FAIL : ESP_OK;
    }
    return ESP_ERR_INVALID_ARG;
}

/// @brief Return synthetic CST816S or CST9220 register blocks with correct
/// address widths.
/// @details Decode register selectors and copy the relevant synthetic chip
/// report to the caller.
esp_err_t i2c_master_transmit_receive(i2c_master_dev_handle_t handle,
    const uint8_t *register_bytes, size_t register_size,
    uint8_t *output, size_t size, int timeout __attribute__((unused)))
{
    if(handle != &i2c_device || register_bytes == NULL || output == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if(fail_i2c_read) {
        return ESP_FAIL;
    }
    if(register_size == 1u) {
        if(register_bytes[0] == 0xA7u && size == 1u) {
            output[0] = 0xB5u;
            return ESP_OK;
        }
        if(register_bytes[0] == 0x01u && size == 1u) {
            output[0] = cst816s_data[0];
            return ESP_OK;
        }
        if(register_bytes[0] == 0x01u && size == sizeof(cst816s_data)) {
            memcpy(output, cst816s_data, size);
            return ESP_OK;
        }
    }
    if(register_size == 2u && register_bytes[0] == 0xD2u &&
       register_bytes[1] == 0x04u && size == 4u) {
        output[0] = simulated_project;
        output[1] = (simulated_project >> 8u);
        output[2] = wrong_chip_id ? 0x17u : 0x20u;
        output[3] = 0x92u;
        return ESP_OK;
    }
    if(register_size == 2u && register_bytes[0] == 0xD0u &&
       register_bytes[1] == 0x00u && size == sizeof(cst9220_data)) {
        ++report_read_count;
        memcpy(output, cst9220_data, size);
        return ESP_OK;
    }
    return ESP_ERR_NOT_FOUND;
}

/// @brief Record reset GPIO events, including active low and release high.
static char event_type[8];
static unsigned event_value[8];
static size_t event_count;
static bool fail_gpio_config;

/// @details Store pin configuration, levels and delays in one ordered sequence.
static void log_reset_event(char type, unsigned value)
{
    assert(event_count < sizeof(event_type));
    event_type[event_count] = type;
    event_value[event_count] = value;
    ++event_count;
}

/// @brief Record GPIO configuration without touching physical hardware.
/// @details Capture output-mode configuration, with a fault switch for reset
/// startup.
esp_err_t gpio_config(const gpio_config_t *config)
{
    assert(config != NULL);
    log_reset_event('c', config->mode);
    return fail_gpio_config ? ESP_FAIL : ESP_OK;
}

/// @brief Capture reset-level transitions with the specified GPIO number.
/// @details Require the configured reset pin and record each high/low
/// transition.
esp_err_t gpio_set_level(gpio_num_t pin, unsigned level)
{
    assert(pin == 18);
    log_reset_event('s', level);
    return ESP_OK;
}

/// @brief Record FreeRTOS task delays without sleeping.
/// @details Record requested timing in ticks instead of making the host
/// regression sleep.
void vTaskDelay(uint32_t ticks)
{
    log_reset_event('t', ticks);
}

/// @brief Prove CST816S I2C, gesture, single-contact and lift-event decoding.
// The two chip families share I2C mocks but not report layouts.
/// @details Check valid coordinates, release state, invalid reports and the
/// 8-bit register protocol.
static void test_cst816s(void)
{
    // Supply controlled register frames and check valid contact,
    // release, malformed input and I2C error handling.
    kct_touch_controllers_device touch_device = {0};
    kct_touch_controllers_point points[3] = {{0}};
    kct_touch_controllers_build_configuration config = {0};
    uint8_t identifier = 0u;
    uint8_t address = 0u;
    uint8_t gesture = 0u;
    size_t count = 0u;
    assert(kct_touch_controllers_get_build_configuration(&config) == ESP_OK);
    assert(config.controller == KCT_TOUCH_CONTROLLERS_CONTROLLER_CST816S &&
        config.i2c_address == 0x15u);
    assert(kct_touch_controllers_probe(&bus,
        KCT_TOUCH_CONTROLLERS_CONTROLLER_CST816S, &address) == ESP_OK);
    assert(address == 0x15u);
    assert(kct_touch_controllers_initialize_from_build_config(&touch_device,
        &i2c_device) == ESP_OK);
    assert(kct_touch_controllers_read_product_identifier(&touch_device,
        &identifier, 1u) == ESP_OK);
    assert(identifier == 0xB5u);

    // Report: gesture 0x05, one contact ID 2, X=0x123 and Y=0x134.
    cst816s_data[0] = 0x05u;
    cst816s_data[1] = 1u;
    cst816s_data[2] = 0x01u;
    cst816s_data[3] = 0x23u;
    cst816s_data[4] = 0x21u;
    cst816s_data[5] = 0x34u;
    assert(kct_touch_controllers_cst816s_read_gesture(&touch_device,
        &gesture) == ESP_OK);
    assert(gesture == 0x05u);
    assert(kct_touch_controllers_read_points(&touch_device, points, 3u,
        &count) == ESP_OK);
    assert(count == 1u && points[0].x_position == 291u && points[0].y_position
        == 239u);
    assert(points[0].contact_identifier == 2u && points[0].is_pressed);
    cst816s_data[2] = 0x41u; // Event 01 = released, not pressed.
    assert(kct_touch_controllers_read_points(&touch_device, points, 3u,
        &count) == ESP_OK && count == 0u);
    // A report that claims too many contacts must be rejected.
    cst816s_data[1] = 2u;
    assert(kct_touch_controllers_read_points(&touch_device, points, 3u,
        &count) == ESP_ERR_INVALID_RESPONSE);
    cst816s_data[1] = 1u;
    fail_i2c_read = true;
    assert(kct_touch_controllers_read_points(&touch_device, points, 3u,
        &count) == ESP_FAIL);
    fail_i2c_read = false;
    assert(kct_touch_controllers_deinitialize(&touch_device) == ESP_OK);
}

/// @brief Construct a packed CST9220 touch report with one or two contact
/// slots.
/// @details Encode one contact in the CST9220 packed report layout for
/// deterministic decoding.
static void set_cst9220_point(unsigned index, uint8_t track, uint8_t status,
    uint16_t x, uint16_t y)
{
    assert(index < 2u);
    uint8_t *record = &cst9220_data[index == 0u ? 0u : 7u];
    record[0] = ((track << 4u) | status);
    record[1] = (x >> 4u);
    record[2] = (y >> 4u);
    record[3] = (((x & 0x0Fu) << 4u) | (y & 0x0Fu));
}

/// @brief Check 0x6854 report ACK, contact filtering, capacity and bad frames.
/// @details Verify multi-contact count and report acknowledgement for current
/// firmware.
static void test_cst9220_current(void)
{
    // The current report layout must decode its coordinates and
    // acknowledge the report without inventing additional contacts.
    kct_touch_controllers_device touch_device = {0};
    kct_touch_controllers_point points[2] = {{0}};
    uint8_t identifier[4] = {0};
    uint8_t address = 0u;
    size_t count = 0u;
    profile.touch_controller_name = "CST9220";
    profile.touch_selection = KCT_DEVICE_CONFIGURATION_TOUCH_SELECTION_CST9220;
    profile.touch_i2c_address = 0x5A;
    kct_touch_controllers_build_configuration config = {0};
    assert(kct_touch_controllers_get_build_configuration(&config) == ESP_OK);
    assert(config.controller == KCT_TOUCH_CONTROLLERS_CONTROLLER_CST9220 &&
        config.i2c_address == 0x5Au);
    assert(kct_touch_controllers_probe(&bus,
        KCT_TOUCH_CONTROLLERS_CONTROLLER_CST9220, &address) == ESP_OK);
    assert(address == 0x5Au);
    assert(kct_touch_controllers_initialize_from_build_config(&touch_device,
        &i2c_device) == ESP_OK);
    assert(kct_touch_controllers_read_product_identifier(&touch_device,
        identifier, 2u) == ESP_ERR_INVALID_SIZE);
    assert(kct_touch_controllers_read_product_identifier(&touch_device,
        identifier, sizeof(identifier)) == ESP_OK);
    assert(identifier[0] == 0x54u && identifier[1] == 0x68u);
    assert(identifier[2] == 0x20u && identifier[3] == 0x92u);
    assert(enter_report_mode_count == 1u &&
        !touch_device.cst9220_legacy_protocol);

    memset(cst9220_data, 0, sizeof(cst9220_data));
    cst9220_data[5] = 2u;
    cst9220_data[6] = 0xABu;
    set_cst9220_point(0u, 1u, 6u, 300u, 70u);
    set_cst9220_point(1u, 2u, 6u, 700u, 400u);
    assert(kct_touch_controllers_read_points(&touch_device, points, 2u,
        &count) == ESP_OK);
    assert(count == 2u && ack_count == 1u && report_read_count == 1u);
    assert(points[0].contact_identifier == 1u && points[0].x_position ==
        300u && points[0].y_position == 70u);
    assert(points[1].contact_identifier == 2u && points[1].x_position ==
        319u && points[1].y_position == 239u);

    set_cst9220_point(1u, 2u, 0u, 700u, 400u);
    assert(kct_touch_controllers_read_points(&touch_device, points, 1u,
        &count) == ESP_OK && count == 1u);
    assert(ack_count == 2u);
    cst9220_data[6] = 0u;
    assert(kct_touch_controllers_read_points(&touch_device, points, 2u,
        &count) == ESP_ERR_NOT_FINISHED);
    assert(ack_count == 3u);
    cst9220_data[6] = 0xABu;
    cst9220_data[5] = 3u;
    assert(kct_touch_controllers_read_points(&touch_device, points, 2u,
        &count) == ESP_ERR_INVALID_RESPONSE);
    assert(ack_count == 4u);
    cst9220_data[5] = 0u;
    // An acknowledgement failure must propagate to the caller.
    fail_ack = true;
    assert(kct_touch_controllers_read_points(&touch_device, points, 2u,
        &count) == ESP_FAIL);
    fail_ack = false;
    fail_i2c_read = true;
    assert(kct_touch_controllers_read_points(&touch_device, points, 2u,
        &count) == ESP_FAIL);
    fail_i2c_read = false;
    assert(kct_touch_controllers_deinitialize(&touch_device) == ESP_OK);
}

/// @brief Verify firmware project 0x542F skips report ACK and switches to D109.
/// @details Verify that the older firmware selects its alternate report command
/// and ACK policy.
static void test_cst9220_legacy(void)
{
    // The legacy firmware layout requires a separate decoding path;
    // its expected coordinates must remain stable.
    simulated_project = 0x542Fu;
    kct_touch_controllers_device touch_device = {0};
    kct_touch_controllers_point point[1] = {{0}};
    size_t count = 0u;
    uint8_t identifier[4];
    const unsigned old_ack_count = ack_count;
    assert(kct_touch_controllers_initialize(&touch_device,
        KCT_TOUCH_CONTROLLERS_CONTROLLER_CST9220,
        &i2c_device, 320u, 240u) == ESP_OK);
    assert(kct_touch_controllers_read_product_identifier(&touch_device,
        identifier, sizeof(identifier)) == ESP_OK);
    assert(touch_device.cst9220_legacy_protocol && enter_normal_mode_count ==
        1u);
    memset(cst9220_data, 0, sizeof(cst9220_data));
    cst9220_data[5] = 1u;
    cst9220_data[6] = 0xABu;
    set_cst9220_point(0u, 0u, 6u, 80u, 90u);
    assert(kct_touch_controllers_read_points(&touch_device, point, 1u,
        &count) == ESP_OK);
    assert(count == 1u && point[0].x_position == 80u && point[0].y_position ==
        90u);
    assert(ack_count == old_ack_count);
    assert(kct_touch_controllers_deinitialize(&touch_device) == ESP_OK);

    wrong_chip_id = true;
    kct_touch_controllers_device bad = {0};
    assert(kct_touch_controllers_initialize(&bad,
        KCT_TOUCH_CONTROLLERS_CONTROLLER_CST9220,
        &i2c_device, 320u, 240u) == ESP_OK);
    assert(kct_touch_controllers_read_points(&bad, point, 1u, &count) ==
        ESP_ERR_NOT_SUPPORTED);
    assert(!bad.cst9220_protocol_initialized);
    wrong_chip_id = false;
    assert(kct_touch_controllers_deinitialize(&bad) == ESP_OK);
}

/// @brief Assert both optional reset helpers use active-low pulse timing.
/// @details Compare the reset-event sequence and ensure a GPIO setup error is
/// reported.
static void test_reset(void)
{
    // The recorded GPIO transitions must show the intended reset
    // polarity and delay ordering rather than relying on host timing.
    // Isolate reset GPIO assertions from CST9220 mode-settling delays.
    event_count = 0u;
    assert(kct_touch_controllers_cst816s_prepare(-1) == ESP_ERR_INVALID_ARG);
    assert(kct_touch_controllers_cst9220_prepare(-1) == ESP_ERR_INVALID_ARG);
    assert(event_count == 0u);
    assert(kct_touch_controllers_cst816s_prepare(18) == ESP_OK);
    assert(event_count == 5u);
    assert(event_type[0] == 'c' && event_type[1] == 's' && event_value[1] ==
        0u);
    assert(event_type[2] == 't' && event_value[2] == 10u);
    assert(event_type[3] == 's' && event_value[3] == 1u);
    assert(event_type[4] == 't' && event_value[4] == 50u);
    event_count = 0u;
    assert(kct_touch_controllers_cst9220_prepare(18) == ESP_OK);
    assert(event_count == 5u && event_value[4] == 100u);
    event_count = 0u;
    // Failed GPIO configuration must prevent a successful reset report.
    fail_gpio_config = true;
    assert(kct_touch_controllers_cst816s_prepare(18) == ESP_FAIL && event_count
        == 1u);
    fail_gpio_config = false;
}

/// @brief Exercise both Hynitron protocols without an ESP32 or I2C hardware.
/// @details Keep the two controller families independent so changing one
/// protocol cannot mask the other.
int main(void)
{
    test_cst816s();
    test_cst9220_current();
    test_cst9220_legacy();
    test_reset();
    puts("CST816S and CST9220 I2C touch controller regressions passed");
    return 0;
}

// End of file.
