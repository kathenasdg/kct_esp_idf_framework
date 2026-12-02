///
/// @file test_gt911_reset.c
///
/// @brief Host-side GT911 and FT6336U reset, I2C, and touch-decoding
/// regressions.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

// Capture ordered reset edges and delays for touch controllers. The virtual I2C
// bus also supplies deterministic identifier and point reports.
// Hardware reads are simulated, but controller setup and decoding use the
// framework implementation. Ordered event logs expose reset polarity, address
// selection and delays while synthetic register reports check touch parsing.

#include <assert.h>
#include <stdint.h>
#include <stdio.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "driver/gpio.h"
#include "esp_rom_sys.h"

#include "kct_touch_controllers.h"
#include "kct_device_configuration_display_controllers.h"

// --- Reset-sequence event log and GPIO failure injection ---
// These events model call order and requested timing; they do not model
// physical signal rise times or real FreeRTOS tick durations.
static unsigned count;
static struct { char kind; int pin; int value; } events[32];
static int fail_on_gpio_set_call;
static int gpio_set_call;

/// @brief Append a GPIO, delay or reset operation to the deterministic event
/// log.
/// @details Event kind 'c' records configuration, 's' pin setting, 't' task
/// ticks and 'u' ROM microseconds; assertion failures catch event overflow.
/// @param kind Operation discriminator used by reset-sequence assertions.
/// @param pin GPIO number for pin operations, otherwise zero.
/// @param value Mode, pin level or requested delay duration.
/// @details Append one reset GPIO or delay operation to a strictly ordered
/// event log.
static void record(char kind,int pin,int value) {
    assert(count < sizeof events / sizeof events[0]);
    events[count].kind=kind; events[count].pin=pin; events[count].value=value;
        ++count;
}

/// @brief Record GPIO direction configuration during controller reset.
/// @details The pin mask is retained to verify reset/interrupt wiring order.
/// @details Capture pull mode and direction to validate the GT911 reset-pin
/// setup.
esp_err_t gpio_config(const gpio_config_t *config) {
    assert(config != NULL);
    record('c', config->pin_bit_mask, config->mode);
    return ESP_OK;
}

/// @brief Record GPIO transitions and optionally inject one set-level failure.
/// @details The GT911 reset driver must restore a safe reset pin after failure.
/// @details Record actual requested output level, including interrupt pin
/// address-selection state.
esp_err_t gpio_set_level(gpio_num_t pin, unsigned level) {
    ++gpio_set_call;
    record('s', pin, level);
    if(gpio_set_call == fail_on_gpio_set_call) return ESP_FAIL;
    return ESP_OK;
}

/// @brief Record requested task-delay ticks rather than actually sleeping.
/// @details Capture tick delays rather than sleeping; ordering matters more
/// than wall-clock duration.
void vTaskDelay(uint32_t ticks) {
    record('t', 0, ticks);
}

/// @brief Record requested microsecond reset setup delays.
/// @details Capture microsecond delays used by short reset pulses.
void esp_rom_delay_us(uint32_t microseconds) {
    record('u', 0, microseconds);
}

/// @brief Validate the exact GT911 address-select GPIO and delay sequence.
/// @details Both possible GT911 addresses are tested because the interrupt
/// pin level during reset selects 0x5D or 0x14.
/// @param address Expected GT911 I2C address.
/// @param expected_int_level Interrupt pin level used to choose that address.
/// @details Check the pin-state order required for a chosen GT911 I2C address.
static void run_sequence(uint8_t address, int expected_int_level) {
    // Begin each reset check with an empty event history and no injected error.
    count=0;gpio_set_call=0;fail_on_gpio_set_call=0;
    assert(kct_touch_controllers_gt911_prepare(38, 3, address) == ESP_OK);
    assert(count == 9u);
    assert(events[0].kind=='c' && events[0].value==GPIO_MODE_OUTPUT);
    assert(events[1].kind=='s' && events[1].pin==38 && events[1].value==0);
    assert(events[2].kind=='s' && events[2].pin==3 &&
        events[2].value==expected_int_level);
    assert(events[3].kind=='t' && events[3].value==10);
    assert(events[4].kind=='u' && events[4].value==200);
    assert(events[5].kind=='s' && events[5].pin==38 && events[5].value==1);
    assert(events[6].kind=='t' && events[6].value==10);
    assert(events[7].kind=='c' && events[7].value==GPIO_MODE_INPUT);
    assert(events[8].kind=='t' && events[8].value==50);
}
// --- Generic touch profile and mocked I2C bus/device ---
// The fixed profile makes generic-adapter behaviour deterministic without
// invoking the YAML generator or connecting physical touch hardware.
// Host-side I2C and profile fixtures for the generic touch adapter.
struct kct_host_i2c_bus { int unused; };
struct kct_host_i2c_device { int unused; };
static struct kct_host_i2c_bus test_bus;
static struct kct_host_i2c_device test_device;
static const kct_device_configuration_profile test_profile = {
    .touch_runtime_supported = true,
    .touch_interface = "I2C",
    .touch_controller_name = "GENERIC",
    .touch_selection = KCT_DEVICE_CONFIGURATION_TOUCH_SELECTION_GENERIC,
    .touch_i2c_address = 0x41,
    .touch_i2c_data_gpio_number = 8,
    .touch_i2c_clock_gpio_number = 4,
    .touch_i2c_clock_frequency_hertz = 100000u,
    .panel_width_pixels = 480u,
    .panel_height_pixels = 272u,
};
/// @brief Supply a fixed generic-touch build profile without the generator.
/// @return The immutable test profile used by the generic adapter regression.
/// @details Return a mutable stand-in for the generated touch/display profile.
const kct_device_configuration_profile
    *kct_device_configuration_get_display_controller_boards_build_profile(void)
{
    return &test_profile;
}
static int ft_simulation;
/// @brief Emulate discovery of a profile-provided generic I2C address.
/// @details FT6336U at 0x38 responds only while its dedicated test is active.
/// @details Only the selected device addresses are considered present.
esp_err_t i2c_master_probe(i2c_master_bus_handle_t bus, uint16_t addr,
    int timeout __attribute__((unused)))
{
    return bus == &test_bus && (addr == 0x41u || (ft_simulation && addr ==
        0x38u))
        ? ESP_OK : ESP_FAIL;
}
/// @brief Hand the touch stack a deterministic mock I2C device handle.
/// @details This fixture accepts the configured generic address only.
/// @details Produce a stable fake device for configuration and read calls.
esp_err_t i2c_master_bus_add_device(i2c_master_bus_handle_t bus,
    const i2c_device_config_t *cfg, i2c_master_dev_handle_t *out)
{
    if(bus != &test_bus || cfg == NULL || out == NULL || cfg->device_address !=
        0x41u)
        return ESP_ERR_INVALID_ARG;
    *out = &test_device;
    return ESP_OK;
}
/// @brief Verify that the same mock I2C device is released.
/// @details Record releasing an I2C device without deleting the bus fixture.
esp_err_t i2c_master_bus_rm_device(i2c_master_dev_handle_t device)
{
    return device == &test_device ? ESP_OK : ESP_FAIL;
}
/// @brief Accept controller register writes without connecting to a bus.
/// @details Simulate the GT911 register-access command and any read
/// acknowledgement.
esp_err_t i2c_master_transmit(i2c_master_dev_handle_t device
    __attribute__((unused)),
    const uint8_t *buffer __attribute__((unused)),
        size_t size __attribute__((unused)),
            int timeout __attribute__((unused)))
{
    return ESP_OK;
}
// --- Synthetic FT6336U register map and read-error injection ---
// The touch count register is 0x02 and point records begin at 0x03.
// A separate flag simulates a failed I2C receive operation.
static uint8_t ft_status;
static uint8_t ft_points[12];
static int ft_read_should_fail;
/// @brief Return synthetic FT6336U register data using one-byte addresses.
/// @details Models chip ID 0xA3, touch status 0x02 and point payload 0x03;
/// fault injection checks that an I2C read failure is propagated to callers.
/// @details Return deterministic controller identification and coordinate
/// registers.
esp_err_t i2c_master_transmit_receive(i2c_master_dev_handle_t device,
    const uint8_t *tx, size_t txlen, uint8_t *rx, size_t rxlen,
        int timeout __attribute__((unused)))
{
    if(ft_simulation && device == &test_device && txlen == 1u && tx != NULL) {
        if(ft_read_should_fail) return ESP_FAIL;
        if(*tx == 0xA3u && rxlen == 1u) { rx[0] = 0x64u; return ESP_OK; }
        if(*tx == 0x02u && rxlen == 1u) { rx[0] = ft_status; return ESP_OK; }
        if(*tx == 0x03u && rxlen <= sizeof(ft_points)) {
            for(size_t i = 0u; i < rxlen; i++) rx[i] = ft_points[i];
            return ESP_OK;
        }
    }
    return ESP_FAIL;
}
static unsigned generic_id_called, generic_points_called;
/// @brief Return the generic touch adapter's synthetic two-byte product ID.
/// @details Checks buffer capacity and records callback invocation count.
/// @details Return fixture identity data through the shared controller
/// interface.
static esp_err_t generic_identifier(kct_touch_controllers_device *device,
    uint8_t *out, size_t capacity)
{
    assert(device->device_handle == &test_device);
    ++generic_id_called;
    if(capacity < 2u) return ESP_ERR_INVALID_SIZE;
    out[0] = 0x12u; out[1] = 0x34u;
    return ESP_OK;
}
/// @brief Produce one intentionally out-of-range generic contact.
/// @details Downstream code should clamp this point to the panel dimensions.
/// @details Return synthetic contact data and expose parsing boundaries.
static esp_err_t generic_points(kct_touch_controllers_device *device,
    kct_touch_controllers_point *points, size_t capacity, size_t *count)
{
    assert(device->device_handle == &test_device);
    ++generic_points_called;
    assert(capacity <= 5u);
    if(capacity == 0u) return ESP_ERR_INVALID_ARG;
    points[0].x_position = 600u;
    points[0].y_position = 300u;
    points[0].is_pressed = true;
    *count = 1u;
    return ESP_OK;
}
/// @brief Verify generic touch build-profile plumbing and callback dispatch.
/// @details Covers address probing, explicit driver registration, product ID
/// sizing, coordinate clamping, contact counts and device teardown.
/// @details Exercise supported controller detection using the generic
/// controller API.
static void generic_controller_regression(void)
{
    // Probe touch identity and point reporting through the
    // controller-independent wrapper, not a direct vendor API.
    kct_touch_controllers_device device = {0};
    kct_touch_controllers_generic_driver driver = {generic_identifier,
        generic_points};
    kct_touch_controllers_point point[2] = {{0}};
    kct_touch_controllers_build_configuration config = {0};
    uint8_t id[2] = {0};
    size_t count = 0u;
    uint8_t addr = 0u;
    i2c_master_dev_handle_t handle = NULL;
    assert(kct_touch_controllers_get_build_configuration(&config) == ESP_OK);
    assert(config.controller == KCT_TOUCH_CONTROLLERS_CONTROLLER_GENERIC);
    assert(kct_touch_controllers_probe_build_configured(&test_bus, &addr) ==
        ESP_OK && addr == 0x41u);
    assert(kct_touch_controllers_probe(&test_bus,
        KCT_TOUCH_CONTROLLERS_CONTROLLER_GENERIC, &addr) ==
            ESP_ERR_NOT_SUPPORTED);
    assert(kct_touch_controllers_add_build_configured_i2c_device(&test_bus,
        &handle) == ESP_OK);
    assert(kct_touch_controllers_initialize_from_build_config(&device,
        handle) == ESP_ERR_NOT_SUPPORTED);
    assert(kct_touch_controllers_initialize_generic_from_build_config(&device,
        handle, NULL) == ESP_ERR_INVALID_ARG);
    assert(kct_touch_controllers_initialize_generic_from_build_config(&device,
        handle, &driver) == ESP_OK);
    assert(device.controller == KCT_TOUCH_CONTROLLERS_CONTROLLER_GENERIC &&
        device.initialized);
    assert(kct_touch_controllers_initialize_generic(&device, handle, 480u,
        272u, &driver) == ESP_ERR_INVALID_STATE);
    assert(kct_touch_controllers_read_product_identifier(&device, id, 1u) ==
        ESP_ERR_INVALID_SIZE);
    assert(kct_touch_controllers_read_product_identifier(&device, id, 2u) ==
        ESP_OK);
    assert(id[0] == 0x12u && id[1] == 0x34u && generic_id_called == 2u);
    assert(kct_touch_controllers_read_points(&device, point, 2u, &count) ==
        ESP_OK);
    assert(count == 1u && point[0].x_position == 479u && point[0].y_position ==
        271u);
    assert(point[0].is_pressed && generic_points_called == 1u);
    assert(kct_touch_controllers_deinitialize(&device) == ESP_OK &&
        !device.initialized);
    assert(kct_touch_controllers_read_points(&device, point, 2u, &count) ==
        ESP_ERR_INVALID_ARG);
    assert(kct_touch_controllers_remove_i2c_device(&handle) == ESP_OK &&
        handle == NULL);
}
/// @brief Verify FT6336U dual-contact decoding and optional reset sequence.
/// @details Tests chip identification, coordinate bounds, contact identifiers,
/// contact weights, lift events, malformed contact counts, failed register
/// reads and the GPIO pulse/delay sequence of its hardware-reset helper.
// Keep FT6336U timing checks isolated from GT911-specific reset logic.
/// @details Exercise FT6336U contact decoding separately from GT911 reset
/// logic.
static void ft6336u_regression(void)
{
    // Check the FT6336U reset and report branch separately
    // from the GT911 address-selection sequence.
    kct_touch_controllers_device touch = {0};
    kct_touch_controllers_point points[2] = {{0}};
    uint8_t identifier = 0u;
    uint8_t addr = 0u;
    size_t n = 99u;
    // Activate the FT6336U-specific register responses at I2C address 0x38.
    ft_simulation = 1;
    ft_status = 2u;
    // Touch 0: down, X=0x0123, Y=0x0045, ID=2, weight=7.
    ft_points[0] = 0x01u; ft_points[1] = 0x23u;
    ft_points[2] = 0x20u; ft_points[3] = 0x45u;
    ft_points[4] = 7u; ft_points[5] = 0u;
    // Touch 1: contact, X=0x02FF, Y=0x01FF, ID=3, weight=9.
    ft_points[6] = 0x82u; ft_points[7] = 0xFFu;
    ft_points[8] = 0x31u; ft_points[9] = 0xFFu;
    ft_points[10] = 9u; ft_points[11] = 0u;
    assert(kct_touch_controllers_probe(&test_bus,
        KCT_TOUCH_CONTROLLERS_CONTROLLER_FT6336U, &addr) == ESP_OK);
    assert(addr == 0x38u);
    assert(kct_touch_controllers_initialize(&touch,
        KCT_TOUCH_CONTROLLERS_CONTROLLER_FT6336U,
                                &test_device, 320u, 480u) == ESP_OK);
    assert(kct_touch_controllers_read_product_identifier(&touch, &identifier,
        1u) == ESP_OK);
    assert(identifier == 0x64u);
    assert(kct_touch_controllers_read_points(&touch, points, 2u, &n) == ESP_OK);
    assert(n == 2u);
    assert(points[0].x_position == 291u && points[0].y_position == 69u);
    assert(points[0].contact_identifier == 2u && points[0].contact_area ==
        7u && points[0].is_pressed);
    assert(points[1].x_position == 319u && points[1].y_position == 479u);
    assert(points[1].contact_identifier == 3u && points[1].contact_area ==
        9u && points[1].is_pressed);
    // A lift event must not be reported as a currently pressed contact.
    ft_points[6] = 0x42u; // lift event: only first point should remain
    assert(kct_touch_controllers_read_points(&touch, points, 2u, &n) ==
        ESP_OK && n == 1u);
    // The FT6336U supports two contacts; three is an invalid status count.
    ft_status = 3u;
    assert(kct_touch_controllers_read_points(&touch, points, 2u, &n) ==
        ESP_ERR_INVALID_RESPONSE);
    ft_status = 1u; ft_read_should_fail = 1;
    assert(kct_touch_controllers_read_points(&touch, points, 2u, &n) ==
        ESP_FAIL);
    ft_read_should_fail = 0;
    ft_status = 0u;
    assert(kct_touch_controllers_read_points(&touch, points, 2u, &n) ==
        ESP_OK && n == 0u);
    assert(kct_touch_controllers_deinitialize(&touch) == ESP_OK);
    ft_simulation = 0;
    count=0;gpio_set_call=0;fail_on_gpio_set_call=0;
    assert(kct_touch_controllers_ft6336u_prepare(-1) == ESP_ERR_INVALID_ARG);
    assert(count == 0u);
    assert(kct_touch_controllers_ft6336u_prepare(18) == ESP_OK);
    assert(count == 5u && events[0].kind=='c' && events[1].kind=='s' &&
           events[1].pin==18 && events[1].value==0 && events[2].kind=='t' &&
           events[3].kind=='s' && events[3].value==1 && events[4].kind=='t');
    assert(events[2].value == 10 && events[4].value == 500);
}

/// @brief Exercise GT911 reset address modes and both touch-controller
/// adapters.
/// @return Zero if all reset, probe, decoding and error-path assertions pass.
// Include valid addresses, invalid GPIO/address combinations and recovery.
/// @details Combine electrical reset sequencing and decoded touch reports in
/// one deterministic host run.
int main(void) {
    run_sequence(0x5Du,0);
    run_sequence(0x14u,1);
    count=0;
    assert(kct_touch_controllers_gt911_prepare(38,3,
        0x55u)==ESP_ERR_INVALID_ARG);
    assert(kct_touch_controllers_gt911_prepare(-1,3,
        0x5Du)==ESP_ERR_INVALID_ARG);
    assert(kct_touch_controllers_gt911_prepare(38,38,
        0x5Du)==ESP_ERR_INVALID_ARG);
    assert(count==0);
    count=0;gpio_set_call=0;fail_on_gpio_set_call=2;
    assert(kct_touch_controllers_gt911_prepare(38,3,0x5Du)==ESP_FAIL);
    assert(count==4 && events[3].kind=='s' && events[3].pin==38 &&
        events[3].value==1);
    generic_controller_regression();
    ft6336u_regression();
    puts("GT911/FT6336U reset, FT6336U decoder and generic adapter "
        "tests passed");
    return 0;
}

// End of file.
