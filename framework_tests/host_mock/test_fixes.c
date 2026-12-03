///
/// @file test_fixes.c
///
/// @brief Host-side regressions for display controllers, SPI framing, motor
/// safety and CNC drivers.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

// Record simulated transactions, allocations, GPIO changes and task
// interleaving. Tests inspect driver cleanup and byte-level protocol choices,
// not physical output.
// This file tests actual display, motor and CNC logic against strict driver
// doubles. Shared counters capture SPI framing, DMA buffer ownership, RGB
// geometry, GPIO state and cross-thread locking instead of physical signals.

#include <assert.h>
#include "kct_resource_configuration.h"
#include <pthread.h>
#include <sched.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "esp_rom_sys.h"
#include "driver/spi_master.h"
#include "esp_lcd_panel_rgb.h"
#include "esp_lcd_panel_ops.h"
#include "esp_heap_caps.h"
#include "esp_memory_utils.h"

#include "kct_display_controllers.h"
#include "kct_display_controllers_qspi.h"
#include "kct_display_controllers_spi.h"
#include "kct_motor_driver.h"
#include "kct_cnc_shield.h"
#include "kct_cnc_motion.h"

// --- Host-side virtual GPIO/PWM state and inter-thread lock monitoring ---
// These counters describe *requested* actions, never electrical pin levels.
// The pthread mutex provides a realistic recursive locking primitive while
// worker_id and event_switches detect interleaved drawing by two callers.
struct kct_mock_semaphore { pthread_mutex_t lock; };
// Record long inter-step waits independently from short STEP pulse widths.
static uint32_t ramp_wait_microseconds[32];
static size_t ramp_wait_count;
static int gpio_levels[GPIO_NUM_MAX];
static int gpio_modes[GPIO_NUM_MAX];
static int gpio_resets[GPIO_NUM_MAX];
static gpio_num_t fail_gpio_pin = GPIO_NUM_NC;
// PWM call counts reveal unsafe ordering during motor direction changes.
static int ledc_set_calls;
static int fail_ledc_set_on_call;
static int ledc_duty_updated[2];
static int ledc_pending[2];
static int saw_direction_with_nonzero_pwm;
static gpio_num_t direction_pin_one = GPIO_NUM_NC;
static gpio_num_t direction_pin_two = GPIO_NUM_NC;
static gpio_num_t display_cs = GPIO_NUM_NC;
static int event_last_id;
static int event_switches;
static _Thread_local int worker_id;
static pthread_mutex_t event_mutex = PTHREAD_MUTEX_INITIALIZER;
// Recursive lock depth must return to zero after every worker.
static int mutex_depth_errors;
static _Thread_local int mutex_depth;


// --- SPI/QSPI bus ownership and protocol decoder ---
// A command begins each logical transfer; the next payload may span several
// DMA-sized transactions while chip select must remain asserted.
struct kct_mock_spi_device { int active; };
static struct kct_mock_spi_device spi_dev;
static spi_bus_config_t spi_bus_last;
static spi_host_device_t spi_selected_host;
static spi_device_interface_config_t spi_device_last;
static int spi_bus_owned;
static int spi_device_owned;
static int spi_acquired;
static int spi_phase;
static int spi_cs_held;
static int spi_pixel_segments;
static size_t spi_pixel_bytes;
static uint16_t spi_expected_color;
static int spi_check_color;
static int spi_register_inline_transfers;
static int spi_register_dma_transfers;
static uint8_t spi_last_cmd[4];
static uint8_t spi_first_cmd[4];
static int spi_header_count;
static int spi_quad_bytes;
// Inject SPI errors only after the bus/device path has been reached.
static int spi_error_next_transfer;
static int spi_error_bus_initialize;
static int spi_error_add_device;
static int spi_cs_keep_count;
static int spi_pixel_frames;
// Queued transfers stay pending until the application collects their result.
// A checksum catches DMA buffers being modified while still in flight.
// Queue slots hold the caller's original transaction until completion.
static spi_transaction_t *spi_pending[2];
static size_t spi_pending_digest[2];
static size_t spi_pending_first;
static size_t spi_pending_count;
static size_t spi_queued_count;
static size_t spi_queue_failure_on_call;
static size_t spi_queue_calls;

static size_t dma_allocations;
static size_t dma_frees;
// Heap limits can be tightened per scenario to exercise chunk fallback.
static size_t adaptive_dma_free = 16000u;
static size_t adaptive_dma_largest = 16000u;
static size_t adaptive_general_free = 16000u;
static size_t adaptive_general_largest = 16000u;
// Allocation limits simulate memory pressure and fragmentation.
static size_t adaptive_fail_above = SIZE_MAX;
static size_t adaptive_last_allocation;
static size_t adaptive_min_allocation = SIZE_MAX;
static const void *incompatible_dma_buffer;
static uint16_t spi_pixel_first;
static const uint8_t *spi_expected_staging_buffer;
// Four-pin display SPI transfers use one data line and a separate D/C pin.
static int spi_four_pin;
static int spi_four_pin_commands;
static int spi_four_pin_bytes;
static int spi_four_pin_pixel_bytes;
static uint8_t spi_four_pin_last_pixels[8];
static uint8_t spi_four_pin_last_command;
static int spi_four_pin_cs_continued;

// --- ST7701S three-wire command capture and parallel RGB panel ---
// Each nine-bit SPI word includes one command/data selection bit and eight
// payload bits. The RGB panel mock records frame geometry and color formats.
// ST7701S 9-bit SPI / RGB mock state.
struct mock_lcd_panel { int active; };
static struct mock_lcd_panel st_panel;
static esp_lcd_rgb_panel_config_t st_panel_cfg;
static uint16_t *st_framebuffer;
static bool st_framebuffer_unavailable;
static unsigned st_direct_draws;
static esp_err_t st_draw_error;
static int st_panel_creations;
static int st_panel_draws;
static size_t st_largest_draw_pixel_count;
static size_t st_total_draw_pixel_count;
static int st_panel_deletes;
// Every clocked ninth bit determines command versus data framing.
static int st_spi_capture;
static int st_spi_falling;
static int st_spi_cs = 12;
static int st_spi_clk = 13;
static int st_spi_data = 14;
static uint16_t st_spi_frames[256];
static size_t st_spi_frames_count;
static unsigned st_spi_bits;
static unsigned st_spi_frame_bits = 9u;
static uint16_t st_spi_word;
static uint16_t st_expected_fill;
static int st_verify_fill;

// Track memory-write commands and inversion toggles separately from framing.
static int spi_memory_commands;
static int spi_last_inversion;

/// @brief Substitute the host heap for ESP-IDF capability allocations.
/// @param bytes Requested buffer length in bytes.
/// @param caps Capability flags (ignored by the host allocator).
/// @return Allocated host buffer, or NULL on allocation failure.
uint8_t *heap_caps_malloc(size_t bytes, unsigned caps)
{
    assert((caps & MALLOC_CAP_8BIT) != 0u ||
        (caps & MALLOC_CAP_DMA) != 0u);
    dma_allocations++;
    adaptive_last_allocation = bytes;
    if(bytes < adaptive_min_allocation) {
        adaptive_min_allocation = bytes;
    }
    if(bytes > adaptive_fail_above) {
        return NULL;
    }
    return malloc(bytes);
}

/// @brief Mock capability-aware free memory and the largest intact block.
/// @details Return the independent general or DMA free-memory budget selected
/// by the scenario.
size_t heap_caps_get_free_size(uint32_t caps)
{
    return (caps & MALLOC_CAP_DMA) != 0u ? adaptive_dma_free :
        adaptive_general_free;
}

/// @details Expose fragmentation independently of total free memory for
/// allocation planning.
size_t heap_caps_get_largest_free_block(uint32_t caps)
{
    return (caps & MALLOC_CAP_DMA) != 0u ? adaptive_dma_largest :
        adaptive_general_largest;
}

/// @details Provide a stable total larger than free memory so availability
/// calculations are meaningful.
size_t heap_caps_get_total_size(uint32_t caps)
{
    return heap_caps_get_free_size(caps) + 16000u;
}

/// @details Approximate the lowest observed availability for budget reporting,
/// not a hardware read.
size_t heap_caps_get_minimum_free_size(uint32_t caps)
{
    return heap_caps_get_free_size(caps) / 2u;
}
/// @brief Release a buffer previously returned by the host heap mock.
/// @param ptr Buffer to release, with the same ownership rules as free().
void heap_caps_free(uint8_t *ptr)
{
    dma_frees++;
    free(ptr);
}

/// @details Reject one designated host pointer to ensure a non-DMA input takes
/// the staging path.
bool esp_ptr_dma_capable(const void *address)
{
    return address != NULL && address != incompatible_dma_buffer;
}
/// @brief Record the SPI bus configuration and claim exclusive mock ownership.
/// @details Validates ESP32-S3 SPI2 host and automatic DMA selection. An
/// injected
/// initialization failure lets the regression test examine resource unwinding.
/// @return ESP_OK for a newly owned mock bus, or ESP_FAIL when fault-injected.
esp_err_t spi_bus_initialize(spi_host_device_t host, const spi_bus_config_t
    *config, int dma) {
    assert((host == SPI2_HOST || host == SPI3_HOST) &&
        dma == SPI_DMA_CH_AUTO);
    spi_selected_host = host;
    assert(spi_bus_owned == 0);
    if(spi_error_bus_initialize) return ESP_FAIL;
    spi_bus_last = *config;
    spi_bus_owned = 1;
    return ESP_OK;
}
/// @brief Register a single SPI device against the already initialized mock
/// bus.
/// @details Captures clock speed, chip-select pin and command-bit
/// configuration.
/// Failure injection exercises cleanup before device ownership is established.
/// @return The mock device handle on success, or ESP_FAIL on injected failure.
esp_err_t spi_bus_add_device(spi_host_device_t host,
    const spi_device_interface_config_t *config,
                             spi_device_handle_t *ret_handle) {
    assert(host == spi_selected_host && spi_bus_owned);
    if(spi_error_add_device) return ESP_FAIL;
    assert(spi_device_owned == 0);
    spi_device_last = *config;
    spi_four_pin = spi_bus_last.miso_io_num == -1;
    spi_device_owned = 1;
    spi_dev.active = 1;
    *ret_handle = &spi_dev;
    return ESP_OK;
}
/// @brief Release the device only after any acquired SPI transaction has ended.
/// @details Asserts bus and device lifetime order to detect premature teardown.
esp_err_t spi_bus_remove_device(spi_device_handle_t h) {
    assert(h == &spi_dev && spi_device_owned && !spi_acquired);
    spi_device_owned = spi_dev.active = 0;
    return ESP_OK;
}
/// @brief Deinitialize the SPI bus once the last mock device is removed.
/// @details A still-attached SPI device is a test failure, not silently freed.
esp_err_t spi_bus_free(spi_host_device_t host) {
    assert(host == spi_selected_host && spi_bus_owned && !spi_device_owned);
    spi_bus_owned = 0;
    return ESP_OK;
}
/// @brief Begin exclusive SPI access and reset the frame-state decoder.
/// @details The transfer validator expects a command header before payload
/// bytes;
/// this mock also asserts blocking bus acquisition semantics.
esp_err_t spi_device_acquire_bus(spi_device_handle_t h,
    uint32_t ticks __attribute__((unused))) {
    assert(h == &spi_dev && spi_device_owned && !spi_acquired && ticks ==
        portMAX_DELAY);
    spi_acquired = 1;
    spi_phase = 0;
    spi_cs_held = 0;
    return ESP_OK;
}
/// @brief Verify that the final transaction releases chip select before bus
/// unlock.
/// @details Both completed transfers and fault-unwinding paths must clear CS.
void spi_device_release_bus(spi_device_handle_t h) {
    assert(h == &spi_dev && spi_acquired);
    assert(spi_phase == 0 || spi_phase == 1 || spi_phase == 2);
    // The driver has completed its last transaction (or failed and unwound).
    assert(!spi_cs_held);
    spi_acquired = 0;
}
/// @brief Decode and validate NV3041A command headers and data transactions.
/// @details Phase zero requires 32-bit 02/32 00 CMD 00 single-line commands.
/// Phase one distinguishes single-line register parameters from QIO pixel data,
/// verifies RGB565 byte order and records continuous-CS DMA chunk boundaries.
/// A synthetic transfer failure tests the driver's recovery and lock release.
/// @return ESP_OK for a validated transfer, or ESP_FAIL when fault-injected.
esp_err_t spi_device_polling_transmit(spi_device_handle_t h,
    spi_transaction_t *t) {
    assert(h == &spi_dev && spi_acquired);
    if(spi_error_next_transfer) {
        spi_error_next_transfer = 0;
        spi_cs_held = 0;
        spi_phase = 2;
        return ESP_FAIL;
    }
    if(spi_expected_staging_buffer != NULL && !(t->flags & SPI_TRANS_USE_TXDATA)) {
        assert(t->tx_buffer == spi_expected_staging_buffer);
    }
    if(spi_four_pin) {
        assert((t->flags & SPI_TRANS_MODE_QIO) == 0u);
        assert(t->length > 0u &&
            t->length <= (size_t)spi_bus_last.max_transfer_sz * 8u);
        assert((t->length & 7u) == 0u);
        const size_t count = t->length / 8u;
        const uint8_t *data = (t->flags & SPI_TRANS_USE_TXDATA) ?
            t->tx_data : t->tx_buffer;
        assert(data != NULL);
        // Four-wire display commands are single bytes with D/C low.
        if(gpio_levels[5] == 0) {
            assert(count == 1u);
            assert(t->flags & SPI_TRANS_USE_TXDATA);
            spi_four_pin_last_command = data[0];
            spi_four_pin_commands++;
        } else {
            assert(gpio_levels[5] == 1);
            spi_four_pin_bytes += (int)count;
            if(spi_four_pin_last_command == 0x2Cu) {
                spi_four_pin_pixel_bytes += (int)count;
                if(count >= sizeof(spi_four_pin_last_pixels)) {
                    memcpy(spi_four_pin_last_pixels, data,
                        sizeof(spi_four_pin_last_pixels));
                }
            }
        }
        if(spi_cs_held) spi_four_pin_cs_continued++;
        spi_cs_held = !!(t->flags & SPI_TRANS_CS_KEEP_ACTIVE);
        return ESP_OK;
    }
    // The first transaction must carry an NV3041A four-byte command header.
    if(spi_phase == 0) {
        assert((t->flags & SPI_TRANS_USE_TXDATA) &&
            !(t->flags & SPI_TRANS_MODE_QIO));
        assert(t->length == 32u);
        memcpy(spi_last_cmd, t->tx_data, 4);
        assert((spi_last_cmd[0] == 0x02u || spi_last_cmd[0] == 0x32u) &&
               spi_last_cmd[1] == 0x00u && spi_last_cmd[3] == 0x00u);
        if(spi_header_count == 0) memcpy(spi_first_cmd, spi_last_cmd,
            sizeof(spi_first_cmd));
        spi_header_count++;
        if(spi_last_cmd[0] == 0x02u && spi_last_cmd[2] ==
            0x2Cu) spi_memory_commands++;
        if(spi_last_cmd[0] == 0x32u &&
           (spi_last_cmd[2] == 0x3Cu || spi_last_cmd[2] ==
               0x2Cu)) spi_pixel_frames++;
        if(spi_last_cmd[2] == 0x20u || spi_last_cmd[2] == 0x21u)
            spi_last_inversion = spi_last_cmd[2];
        spi_cs_held = !!(t->flags & SPI_TRANS_CS_KEEP_ACTIVE);
        if(spi_cs_held) spi_cs_keep_count++;
        spi_phase = spi_cs_held ? 1 : 2;
    } else if(spi_phase == 1) {
        // Subsequent transactions are parameter bytes or packed RGB565 pixels.
        assert(spi_cs_held);
        // Match the bus limit, catching transfers larger than configured.
        assert(t->length > 0u &&
            t->length <= (size_t)spi_bus_last.max_transfer_sz * 8u &&
            (t->length & 7u) == 0u);
        const size_t bytes = t->length / 8u;
        // Register parameters must be single-line; only pixel data uses QIO.
        if(spi_last_cmd[0] == 0x02u) {
            assert((t->flags & SPI_TRANS_MODE_QIO) == 0u);
            if(bytes <= sizeof(t->tx_data)) {
                assert((t->flags & SPI_TRANS_USE_TXDATA) != 0u);
                spi_register_inline_transfers++;
            } else {
                assert((t->flags & SPI_TRANS_USE_TXDATA) == 0u);
                spi_register_dma_transfers++;
            }
        } else {
            assert((t->flags & SPI_TRANS_MODE_QIO) != 0u);
            assert((t->flags & SPI_TRANS_USE_TXDATA) == 0u);
            spi_quad_bytes += bytes;
        }
        const uint8_t *payload = (t->flags & SPI_TRANS_USE_TXDATA)
            ? t->tx_data : t->tx_buffer;
        assert(payload != NULL);
        if(spi_last_cmd[0] == 0x32u &&
           (spi_last_cmd[2] == 0x3Cu || spi_last_cmd[2] == 0x2Cu)) {
            assert((bytes & 1u) == 0u);
            spi_pixel_first = ((payload[0] << 8u) | payload[1]);
            spi_pixel_segments++;
            spi_pixel_bytes += bytes;
            if(spi_check_color) {
                for(size_t i = 0; i < bytes; i += 2u) {
                    uint16_t pixel = ((payload[i] << 8u) | payload[i + 1u]);
                    assert(pixel == spi_expected_color);
                }
            }
        }
        spi_cs_held = !!(t->flags & SPI_TRANS_CS_KEEP_ACTIVE);
        if(spi_cs_held) spi_cs_keep_count++;
        else spi_phase = 2;
    } else abort();
    return ESP_OK;
}

/// @brief Produce a small checksum of the queued DMA bytes.
/// @details A changed checksum means data was overwritten before completion.
/// @details The digest detects premature reuse of a queued DMA buffer before
/// completion.
static size_t spi_mock_digest(const spi_transaction_t *transaction)
{
    size_t checksum = 2166136261u;
    const size_t count = transaction->length / 8u;
    for(size_t i = 0u; i < count; i++) {
        checksum = (checksum ^ transaction->tx_buffer[i]) * 16777619u;
    }
    return checksum;
}

/// @brief Retain a descriptor until the matching result is collected.
/// @details Preserve the caller-owned transaction until its result is
/// collected; full queues must be visible.
esp_err_t spi_device_queue_trans(spi_device_handle_t handle,
    spi_transaction_t *transaction, uint32_t ticks)
{
    assert(handle == &spi_dev);
    assert(transaction != NULL && transaction->tx_buffer != NULL);
    if(transaction->flags & SPI_TRANS_VARIABLE_CMD) {
        const spi_transaction_ext_t *extended = (const spi_transaction_ext_t *)transaction;
        assert(!spi_acquired && ticks == 0u && !spi_cs_held);
        assert(extended->command_bits == 8u && extended->address_bits == 24u);
        assert(transaction->cmd == 0x32u);
        assert(transaction->addr == 0x003C00u || transaction->addr == 0x002C00u);
        assert(transaction->flags == (SPI_TRANS_MODE_QIO | SPI_TRANS_VARIABLE_CMD |
            SPI_TRANS_VARIABLE_ADDR | SPI_TRANS_DMA_BUFFER_ALIGN_MANUAL));
        assert(transaction->length <= (size_t)spi_bus_last.max_transfer_sz * 8u);
    } else if(spi_four_pin) {
        assert(!spi_acquired && ticks == 0u && !spi_cs_held);
        assert(gpio_levels[5] == 1 && spi_four_pin_last_command == 0x2Cu);
        assert(transaction->flags == SPI_TRANS_DMA_BUFFER_ALIGN_MANUAL);
        assert(transaction->length <= (size_t)spi_bus_last.max_transfer_sz * 8u);
    } else {
        assert(spi_acquired && ticks == portMAX_DELAY);
    }
    assert(spi_pending_count < 2u);
    spi_queue_calls++;
    if(spi_queue_failure_on_call == spi_queue_calls) {
        return ESP_FAIL;
    }
    const size_t slot = (spi_pending_first + spi_pending_count) % 2u;
    spi_pending[slot] = transaction;
    spi_pending_digest[slot] = spi_mock_digest(transaction);
    spi_pending_count++;
    spi_queued_count++;
    return ESP_OK;
}

/// @brief Finish the oldest queued transfer and inspect unmodified DMA data.
/// @details Validate queued payload content before releasing a pending
/// transaction slot.
esp_err_t spi_device_get_trans_result(spi_device_handle_t handle,
    spi_transaction_t **transaction, uint32_t ticks)
{
    assert(handle == &spi_dev);
    assert(transaction != NULL && spi_pending_count > 0u);
    const size_t slot = spi_pending_first;
    spi_transaction_t *finished = spi_pending[slot];
    const bool native = spi_four_pin || (finished->flags & SPI_TRANS_VARIABLE_CMD) != 0u;
    if(native) {
        assert(!spi_acquired);
        if(ticks == 0u) return ESP_ERR_TIMEOUT;
    } else {
        assert(spi_acquired && ticks == portMAX_DELAY);
    }
    assert(spi_pending_digest[slot] == spi_mock_digest(finished));
    spi_pending_count--;
    spi_pending_first = (spi_pending_first + 1u) % 2u;
    *transaction = finished;
    if(spi_four_pin) {
        assert(gpio_levels[5] == 1 && !spi_cs_held);
        const size_t bytes = finished->length / 8u;
        spi_four_pin_pixel_bytes += (int)bytes;
        if(bytes >= sizeof(spi_four_pin_last_pixels)) {
            memcpy(spi_four_pin_last_pixels, finished->tx_buffer,
                sizeof(spi_four_pin_last_pixels));
        }
        return ESP_OK;
    }
    if(native) {
        spi_pixel_bytes += finished->length / 8u;
        return ESP_OK;
    }
    return spi_device_polling_transmit(handle, finished);
}

/// @brief Construct a single host ST7701S RGB panel and capture its settings.
/// @details Enforces ESP-IDF 6.1 explicit RGB565 in/out format, 16 data lines,
/// nonzero dimensions and expected pixel clock before granting a mock handle.
esp_err_t esp_lcd_new_rgb_panel(const esp_lcd_rgb_panel_config_t *cfg,
                                  esp_lcd_panel_handle_t *out) {
    assert(cfg->data_width == 16 && cfg->num_fbs == 1u);
    assert(cfg->in_color_format == LCD_COLOR_FMT_RGB565);
    assert(cfg->out_color_format == LCD_COLOR_FMT_RGB565);
    assert(cfg->timings.h_res > 0 && cfg->timings.v_res > 0);
    assert(cfg->pclk_gpio_num == 30 && cfg->timings.pclk_hz == 12000000);
    assert(!st_panel.active);
    st_panel_cfg = *cfg;
    assert(st_framebuffer == NULL);
    st_framebuffer = calloc((size_t)cfg->timings.h_res * cfg->timings.v_res,
        sizeof(uint16_t));
    assert(st_framebuffer != NULL);
    st_panel.active = 1;
    st_panel_creations++;
    *out = &st_panel;
    return ESP_OK;
}
/// @brief Return the driver's framebuffer, or inject a mandatory-path error.
esp_err_t esp_lcd_rgb_panel_get_frame_buffer(esp_lcd_panel_handle_t p,
    uint32_t count, void **fb0, ...)
{
    assert(p == &st_panel && p->active && count == 1u && fb0 != NULL);
    if(st_framebuffer_unavailable) return ESP_ERR_NOT_SUPPORTED;
    *fb0 = st_framebuffer;
    return ESP_OK;
}

/// @brief Confirm that the RGB panel is initialized only while allocated.
esp_err_t esp_lcd_panel_init(esp_lcd_panel_handle_t p) {
    assert(p == &st_panel && p->active);
    return ESP_OK;
}
/// @brief Mark the RGB panel released and count resource cleanup events.
esp_err_t esp_lcd_panel_del(esp_lcd_panel_handle_t p) {
    assert(p == &st_panel && p->active);
    p->active = 0;
    free(st_framebuffer);
    st_framebuffer = NULL;
    st_panel_deletes++;
    return ESP_OK;
}
/// @brief Verify RGB panel draw bounds and optional exact RGB565 fill contents.
/// @details The mock checks rectangle extents against the configured resolution
/// and counts operations; it does not emulate display scan-out timing.
/// @details Record transferred pixels and reject drawing outside configured RGB
/// geometry.
esp_err_t esp_lcd_panel_draw_bitmap(esp_lcd_panel_handle_t p, int x0,
                                  int y0, int x1, int y1,
                        const uint16_t *pixels) {
    assert(p == &st_panel && p->active);
    assert(x0 >= 0 && y0 >= 0 && x1 > x0 && y1 > y0);
    assert(x1 >= 0 && y1 >= 0);
    const unsigned int x_end = x1;
    const unsigned int y_end = y1;
    assert(x_end <= st_panel_cfg.timings.h_res && y_end <=
        st_panel_cfg.timings.v_res);
    assert(pixels != NULL);
    if(st_draw_error != ESP_OK) return st_draw_error;
    const size_t stride = st_panel_cfg.timings.h_res;
    if(pixels == st_framebuffer) {
        st_direct_draws++;
    } else {
        for(int y = y0; y < y1; y++) {
            memcpy(st_framebuffer + (size_t)y * stride + x0,
                pixels + (size_t)(y-y0) * (x1-x0),
                (size_t)(x1-x0) * sizeof(uint16_t));
        }
    }
    // Verify actual framebuffer contents including its physical row stride.
    if(st_verify_fill) {
        for(int y = y0; y < y1; y++) {
            for(int x = x0; x < x1; x++) {
                assert(st_framebuffer[(size_t)y * stride + x] ==
                    st_expected_fill);
            }
        }
    }
    const size_t draw_pixels = (x1 - x0) * (y1 - y0);
    if(draw_pixels > st_largest_draw_pixel_count) {
        st_largest_draw_pixel_count = draw_pixels;
    }
    st_total_draw_pixel_count += draw_pixels;
    st_panel_draws++;
    return ESP_OK;
}

/// @brief Reset the SPI, GPIO, PWM and panel state needed by the next test.
/// @details Clears bus/device ownership, selected counters and injected faults
/// while each individual test sets up its remaining expectations explicitly.
/// @details Clear operation counts and injected driver faults between cases to
/// prevent order-dependent results.
static void reset_mocks(void) {
    assert(spi_pending_count == 0u);
    memset(spi_pending, 0, sizeof(spi_pending));
    spi_pending_first = 0u;
    spi_pending_count = 0u;
    spi_queued_count = 0u;
    spi_queue_failure_on_call = 0u;
    spi_queue_calls = 0u;
    adaptive_dma_free = 16000u;
    adaptive_dma_largest = 16000u;
    adaptive_general_free = 16000u;
    adaptive_general_largest = 16000u;
    adaptive_fail_above = SIZE_MAX;
    adaptive_last_allocation = 0u;
    adaptive_min_allocation = SIZE_MAX;
    memset(gpio_levels, 0, sizeof(gpio_levels));
    memset(gpio_modes, 0, sizeof(gpio_modes));
    memset(gpio_resets, 0, sizeof(gpio_resets));
    memset(ledc_duty_updated, 0, sizeof(ledc_duty_updated));
    memset(ledc_pending, 0, sizeof(ledc_pending));
    fail_gpio_pin = GPIO_NUM_NC;
    ledc_set_calls = 0;
    fail_ledc_set_on_call = 0;
    saw_direction_with_nonzero_pwm = 0;
    direction_pin_one = GPIO_NUM_NC;
    direction_pin_two = GPIO_NUM_NC;
    display_cs = GPIO_NUM_NC;
    event_last_id = 0;
    event_switches = 0;
    mutex_depth_errors = 0;
    spi_bus_owned = 0;
    spi_four_pin = 0;
    spi_four_pin_commands = 0;
    spi_four_pin_bytes = 0;
    spi_four_pin_pixel_bytes = 0;
    spi_four_pin_last_command = 0u;
    spi_four_pin_cs_continued = 0;
    spi_device_owned = 0;
    spi_acquired = 0;
    spi_phase = 0;
    spi_header_count = 0;
    memset(spi_first_cmd, 0, sizeof(spi_first_cmd));
    spi_quad_bytes = 0;
    spi_register_inline_transfers = 0;
    spi_register_dma_transfers = 0;
    spi_error_next_transfer = 0;
    spi_error_bus_initialize = 0;
    spi_error_add_device = 0;
    spi_cs_keep_count = 0;
    spi_pixel_frames = 0;
    spi_pixel_first = 0;
    spi_expected_staging_buffer = NULL;
    spi_memory_commands = 0;
    spi_last_inversion = -1;
    assert(st_framebuffer == NULL);
    st_panel.active = 0;
    st_framebuffer_unavailable = false;
    st_direct_draws = 0u;
    st_draw_error = ESP_OK;
    st_panel_creations = 0;
    st_panel_draws = 0;
    st_largest_draw_pixel_count = 0u;
    st_total_draw_pixel_count = 0u;
    st_panel_deletes = 0;
    st_spi_capture = 0;
    st_spi_falling = 0;
    st_spi_frames_count = 0;
    st_spi_bits = 0;
    st_spi_word = 0;
    st_verify_fill = 0;

}

/// @brief Allocate a pthread-backed recursive mutex for FreeRTOS host testing.
/// @details Recursive behavior is required because display drawing can enter
/// lower-level API functions that acquire the same transaction mutex.
/// @details A recursive mutex allows nested drawing helpers to share the same
/// display lock.
SemaphoreHandle_t xSemaphoreCreateRecursiveMutex(void) {
    struct kct_mock_semaphore *s = calloc(1, sizeof(*s));
    pthread_mutexattr_t attr;
    assert(s != NULL);
    assert(pthread_mutexattr_init(&attr) == 0);
    assert(pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE) == 0);
    assert(pthread_mutex_init(&s->lock, &attr) == 0);
    assert(pthread_mutexattr_destroy(&attr) == 0);
    return s;
}
/// @brief Acquire the host recursive mutex and track nested lock depth.
/// @details Thread-local depth accounting verifies the display serializes GPIO
/// activity for a whole drawing operation, not merely one byte at a time.
/// @details Count lock depth and serialize the simulated SPI/GPIO bus across
/// pthread workers.
int xSemaphoreTakeRecursive(SemaphoreHandle_t s,
    uint32_t ticks __attribute__((unused))) {
    assert(pthread_mutex_lock(&s->lock) == 0);
    mutex_depth++;
    return pdTRUE;
}
/// @brief Release a recursive lock, recording unmatched releases as test
/// errors.
/// @details Detect release mismatches; resource ownership must unwind after
/// failed transfers too.
int xSemaphoreGiveRecursive(SemaphoreHandle_t s) {
    if(mutex_depth <= 0) mutex_depth_errors++;
    mutex_depth--;
    assert(pthread_mutex_unlock(&s->lock) == 0);
    return pdTRUE;
}
/// @brief Destroy and free a recursive mutex after display deinitialization.
/// @details Release the host recursive mutex only after the corresponding
/// display lifecycle ends.
void vSemaphoreDelete(SemaphoreHandle_t s) {
    assert(pthread_mutex_destroy(&s->lock) == 0);
    free(s);
}
/// @brief Yield the current host thread at FreeRTOS cooperative-yield points.
/// @details No scheduler tick duration is emulated; interleaving is sufficient
/// for the two-thread display atomicity regression.
void vTaskDelay(uint32_t ticks __attribute__((unused))) { sched_yield(); }
/// @brief Accept ROM microsecond delay calls without sleeping on the host.
void esp_rom_delay_us(uint32_t microseconds) { // ??? TODO REVIEW.
    if(microseconds >= 10u && ramp_wait_count < 32u) {
        ramp_wait_microseconds[ramp_wait_count++] = microseconds;
    }
}
/// @brief Record requested GPIO modes and reject out-of-range pin numbers.
esp_err_t gpio_set_direction(gpio_num_t pin, int mode) {
    assert(pin >= 0 && pin < GPIO_NUM_MAX);
    gpio_modes[pin] = mode;
    return ESP_OK;
}
/// @brief Record GPIO output levels and decode timing-sensitive pin activity.
/// @details Detects direction changes while PWM duty remains nonzero,
/// reconstructs
/// nine-bit ST7701S SPI frames on the configured clock edge, and records
/// chip-select activity by thread to check display-operation atomicity.
/// Individual pins can be configured to fail for teardown regression tests.
/// @details Record pin state and flag direction changes while a motor PWM
/// channel is still driven.
esp_err_t gpio_set_level(gpio_num_t pin, unsigned int level) {
    assert(pin >= 0 && pin < GPIO_NUM_MAX);
    if(pin == fail_gpio_pin) return ESP_FAIL;
    if((pin == direction_pin_one || pin == direction_pin_two) &&
        (ledc_duty_updated[0] != 0 || ledc_duty_updated[1] != 0)) {
        saw_direction_with_nonzero_pwm = 1;
    }
    gpio_levels[pin] = level;
    // Reconstruct ST7701S words on the configured active SPI clock edge.
    if(st_spi_capture) {
        if(pin == st_spi_cs && level == 0u) {
            st_spi_bits = 0;
            st_spi_word = 0;
        }
        if(pin == st_spi_clk && level == (st_spi_falling ? 0u : 1u) &&
            gpio_levels[st_spi_cs] == 0) {
            st_spi_word = ((st_spi_word << 1u) | gpio_levels[st_spi_data]);
            st_spi_bits++;
            if(st_spi_bits == st_spi_frame_bits) {
                assert(st_spi_frames_count <
                    sizeof(st_spi_frames)/sizeof(st_spi_frames[0]));
                st_spi_frames[st_spi_frames_count++] = st_spi_word;
                st_spi_bits = 0;
                st_spi_word = 0;
            }
        }
    }

    // Count only cross-thread switches; nested calls must hold the same lock.
    if(pin == display_cs && worker_id) {
        assert(mutex_depth >= 1);
        pthread_mutex_lock(&event_mutex);
        if(event_last_id && event_last_id != worker_id) event_switches++;
        event_last_id = worker_id;
        pthread_mutex_unlock(&event_mutex);
    }
    return ESP_OK;
}
/// @brief Record a GPIO reset for ownership and safe-teardown assertions.
esp_err_t gpio_reset_pin(gpio_num_t pin) {
    assert(pin >= 0 && pin < GPIO_NUM_MAX);
    gpio_modes[pin] = 0;
    gpio_resets[pin]++;
    return ESP_OK;
}
/// @brief Accept pull-mode requests without modelling physical pull resistors.
esp_err_t gpio_set_pull_mode(gpio_num_t pin __attribute__((unused)),
    int mode __attribute__((unused))) { return ESP_OK; }
/// @brief Return the most recently written mock GPIO logic level.
int gpio_get_level(gpio_num_t pin) { return gpio_levels[pin]; }
/// @brief Accept LEDC timer setup; only PWM transition order is tested.
esp_err_t ledc_timer_config(const ledc_timer_config_t *c
    __attribute__((unused))) { return ESP_OK; }
/// @brief Accept LEDC channel setup; no physical PWM waveform is generated.
esp_err_t ledc_channel_config(const ledc_channel_config_t *c
    __attribute__((unused))) { return ESP_OK; }
/// @brief Commit zero duty to a stopped channel in the mock PWM state.
esp_err_t ledc_stop(ledc_mode_t mode __attribute__((unused)),
    ledc_channel_t channel, uint32_t idle __attribute__((unused))) {
    ledc_duty_updated[channel] = 0; return ESP_OK;
}
/// @brief Stage a requested PWM duty without committing it to the output.
/// @details The configurable failing call simulates a hardware write error
/// after the motor driver has completed its zero-duty break-before-make phase.
/// @details Accept or reject a requested duty value before the separate update
/// operation commits it.
esp_err_t ledc_set_duty(ledc_mode_t mode __attribute__((unused)),
    ledc_channel_t channel, uint32_t duty) {
    ledc_set_calls++;
    if(ledc_set_calls == fail_ledc_set_on_call) return ESP_FAIL;
    ledc_pending[channel] = duty;
    return ESP_OK;
}
/// @brief Commit the pending channel duty, modelling LEDC's update step.
/// @details Model PWM hardware latching the pending value, needed for safe
/// direction reversal checks.
esp_err_t ledc_update_duty(ledc_mode_t mode __attribute__((unused)),
    ledc_channel_t channel) {
    ledc_duty_updated[channel] = ledc_pending[channel];
    return ESP_OK;
}
/// @brief Pretend a UART frame was written and report its byte count.
/// @details The frame parser regressions validate data locally, not on a serial
/// line.
int uart_write_bytes(uart_port_t uart_num __attribute__((unused)),
    const void *data __attribute__((unused)), size_t size) {
    return size;
}

/// @brief Build a valid ILI6485 four-wire software SPI configuration fixture.
/// @details The tiny custom initialization table avoids dependence on any board
/// pins while letting GPIO conflict and recursive mutex tests initialize a
/// display.
static kct_display_controllers_configuration sample_display(void) {
    kct_display_controllers_configuration c = {0};
    c.controller = KCT_DISPLAY_CONTROLLERS_CONTROLLER_ILI6485;
    // Preserve software-SPI regression coverage for custom initialization
    // tables.
    static const kct_display_controllers_initialization_command init[] = {
        { .command = 0x11u, .data_bytes = NULL, .data_size = 0u,
            .delay_after_milliseconds = 0u }
    };
    c.initialization_commands = init;
    c.initialization_command_count = sizeof init / sizeof init[0];
    c.chip_select_gpio_number = 1;
    c.clock_gpio_number = 2;
    c.data_gpio_number = 3;
    c.data_command_gpio_number = 4;
    c.reset_gpio_number = GPIO_NUM_NC;
    c.panel_width_pixels = 70;
    c.panel_height_pixels = 70;
    c.rotation = KCT_DISPLAY_CONTROLLERS_ROTATION_ZERO;
    return c;
}
/// @brief Reject duplicate display GPIO assignments and invalid controller IDs.
/// @details Also locks in the published enum ordering for NV3041A, ILI6485,
/// ST7701S and ST7796S to catch accidental application-visible renumbering.
/// @details No failed validation path may leave an initialised or
/// configuration-owning display.
static void test_duplicate_gpio(void) {
    // Reject ownership collisions before any peripheral starts
    // using a GPIO reserved by another framework component.
    kct_display_controllers_configuration c = sample_display();
    kct_display_controllers d = {0};

    // The primary NV3041A controller must be the zero-valued enum entry.
    assert(KCT_DISPLAY_CONTROLLERS_CONTROLLER_NV3041A == 0);
    assert(KCT_DISPLAY_CONTROLLERS_CONTROLLER_ILI6485 == 1);
    c.controller = -1;
    assert(kct_display_controllers_initialize(&d, &c) == ESP_ERR_INVALID_ARG);
    assert(KCT_DISPLAY_CONTROLLERS_CONTROLLER_ST7701S == 2);
    assert(KCT_DISPLAY_CONTROLLERS_CONTROLLER_ST7796S == 3);
    assert(KCT_DISPLAY_CONTROLLERS_CONTROLLER_ST7262 == 4);
    assert(KCT_DISPLAY_CONTROLLERS_CONTROLLER_CO5300 == 5);
    c.controller = 99;
    assert(kct_display_controllers_initialize(&d, &c) == ESP_ERR_INVALID_ARG);
    c = sample_display();
    c.clock_gpio_number = c.chip_select_gpio_number;
    assert(kct_display_controllers_initialize(&d, &c) == ESP_ERR_INVALID_ARG);
    assert(d.configuration_captured == false);
    c = sample_display();
    c.reset_gpio_number = c.data_gpio_number;
    assert(kct_display_controllers_initialize(&d, &c) == ESP_ERR_INVALID_ARG);
    c = sample_display();
    c.backlight_gpio_configured = true;
    c.backlight_gpio_number = c.data_command_gpio_number;
    assert(kct_display_controllers_initialize(&d, &c) == ESP_ERR_INVALID_ARG);
}
/// @brief Draw a full rectangle as thread one of the display lock test.
/// @param arg Caller-owned initialized display object.
/// @return NULL when the full drawing operation has completed.
static void *display_worker(void *arg) {
    kct_display_controllers *d = arg;
    worker_id = 1;
    assert(kct_display_controllers_fill_rectangle(d, 0, 0, 69, 69, 0x1234u) ==
        ESP_OK);
    return NULL;
}
/// @brief Draw a second, differently coloured rectangle from another thread.
/// @param arg Same caller-owned display object shared with thread one.
/// @return NULL when the other drawing operation has completed.
static void *display_worker_two(void *arg) {
    kct_display_controllers *d = arg;
    worker_id = 2;
    assert(kct_display_controllers_fill_rectangle(d, 0, 0, 69, 69, 0x5678u) ==
        ESP_OK);
    return NULL;
}
/// @brief Verify whole-operation display mutex isolation across pthreads.
/// @details A valid implementation may execute the two fills in either order,
/// but must not interleave the command/CS events of their independent draws.
/// Also checks cleanup and unsupported ILI6485 90-degree rotation.
/// @details Whole fill operations may run in either order but their SPI/GPIO
/// events must not interleave.
static void test_mutex(void) {
    // Concurrent display workers must never interleave writes while
    // a drawing operation owns the recursive bus lock.
    kct_display_controllers_configuration c = sample_display();
    kct_display_controllers d = {0};
    pthread_t a, b;
    reset_mocks();
    assert(kct_display_controllers_initialize(&d, &c) == ESP_OK);
    uint16_t active_width = 0u;
    uint16_t active_height = 0u;
    assert(kct_display_controllers_get_dimensions(&d, &active_width,
        &active_height) == ESP_OK);
    assert(active_width == d.active_width_pixels && active_height ==
        d.active_height_pixels);
    display_cs = c.chip_select_gpio_number;
    assert(pthread_create(&a, NULL, display_worker, &d) == 0);
    assert(pthread_create(&b, NULL, display_worker_two, &d) == 0);
    assert(pthread_join(a, NULL) == 0);
    assert(pthread_join(b, NULL) == 0);
    assert(event_switches <= 1); // A full logical fill is atomic across tasks.
    assert(mutex_depth_errors == 0);
    assert(kct_display_controllers_set_qspi_scratch_buffer(&d,
        NULL, 0u) == ESP_ERR_NOT_SUPPORTED);
    assert(kct_display_controllers_set_rotation(&d,
        KCT_DISPLAY_CONTROLLERS_ROTATION_NINETY) == ESP_ERR_NOT_SUPPORTED);
    assert(kct_display_controllers_deinitialize(&d) == ESP_OK);
    assert(d.transaction_mutex == NULL);
}
/// @brief Construct a TB6612FNG DC motor fixture with standby and two PWM
/// channels.
/// @details Pins are distinct host integers; the test checks control ordering
/// and retained safe output state rather than any electrical characteristics.
static kct_motor_driver_configuration sample_tb(void) {
    kct_motor_driver_configuration c = {0};
    c.driver_model = KCT_MOTOR_DRIVER_TB6612FNG;
    c.standby_gpio_number = 10;
    c.motor_one_input_one_gpio_number = 11;
    c.motor_one_input_two_gpio_number = 12;
    c.motor_two_input_one_gpio_number = 13;
    c.motor_two_input_two_gpio_number = 14;
    c.pwm_channel_one_configuration.gpio_num = 15;
    c.pwm_channel_two_configuration.gpio_num = 16;
    c.pwm_timer_configuration.freq_hz = 10000;
    c.pwm_timer_configuration.duty_resolution = 10;
    c.pwm_timer_configuration.speed_mode = 0;
    c.pwm_timer_configuration.timer_num = 0;
    c.pwm_channel_one_configuration.speed_mode = 0;
    c.pwm_channel_two_configuration.speed_mode = 0;
    c.pwm_channel_one_configuration.timer_sel = 0;
    c.pwm_channel_two_configuration.timer_sel = 0;
    c.pwm_channel_one_configuration.channel = 0;
    c.pwm_channel_two_configuration.channel = 1;
    return c;
}
/// @brief Construct a DRV8825 stepper configuration with optional pins omitted.
static kct_motor_driver_configuration sample_stepper(void) {
    kct_motor_driver_configuration c = {0};
    c.driver_model = KCT_MOTOR_DRIVER_DRV8825;
    c.step_gpio_number = 20;
    c.direction_gpio_number = 21;
    c.enable_gpio_number = 22;
    c.microstep_one_gpio_number = GPIO_NUM_NC;
    c.microstep_two_gpio_number = GPIO_NUM_NC;
    c.microstep_three_gpio_number = GPIO_NUM_NC;
    return c;
}
/// @brief Check motor speed reversal, fault handling and safe shutdown states.
/// @details A direction change must first commit zero PWM duty. A simulated
/// failure after that zero commit must leave TB6612 standby asserted safely.
/// Also validates DRV8825 enable retention and teardown retry after GPIO error.
/// @details Check that a failed zero-duty or GPIO operation leaves the motor in
/// a safe state.
static void test_motor_safety(void) {
    // Direction and PWM state must not combine into an unsafe
    // output during enable, stop or injected GPIO failure.
    kct_motor_driver driver = {0};
    kct_motor_driver_configuration tb = sample_tb();
    reset_mocks();
    assert(kct_motor_driver_initialize(&driver, &tb) == ESP_OK);
    direction_pin_one = tb.motor_one_input_one_gpio_number;
    direction_pin_two = tb.motor_one_input_two_gpio_number;
    assert(kct_motor_driver_set_enabled(&driver, true) == ESP_OK);
    assert(kct_motor_driver_set_tb6612_motor_speed(&driver, 1, 900) == ESP_OK);
    assert(ledc_duty_updated[0] > 0);
    assert(kct_motor_driver_set_tb6612_motor_speed(&driver, 1, -900) == ESP_OK);
    assert(!saw_direction_with_nonzero_pwm);
    // Force a failure after zero-duty has been committed, then check standby.
    // Fail requested speed after zero-duty commit.
    fail_ledc_set_on_call = ledc_set_calls + 2;
    assert(kct_motor_driver_set_tb6612_motor_speed(&driver, 1, 300) ==
        ESP_FAIL);
    assert(gpio_levels[tb.standby_gpio_number] == 0);
    assert(kct_motor_driver_deinitialize(&driver) == ESP_OK);
    assert(gpio_resets[tb.standby_gpio_number] == 0);
    assert(gpio_modes[tb.standby_gpio_number] == GPIO_MODE_OUTPUT);
    assert(gpio_levels[tb.standby_gpio_number] == 0);

    reset_mocks();
    memset(&driver, 0, sizeof(driver));
    kct_motor_driver_configuration stepper = sample_stepper();
    assert(kct_motor_driver_initialize(&driver, &stepper) == ESP_OK);
    assert(kct_motor_driver_set_enabled(&driver, true) == ESP_OK);
    assert(kct_motor_driver_deinitialize(&driver) == ESP_OK);
    assert(gpio_resets[stepper.enable_gpio_number] == 0);
    assert(gpio_modes[stepper.enable_gpio_number] == GPIO_MODE_OUTPUT);
    assert(gpio_levels[stepper.enable_gpio_number] == 1);

    reset_mocks();
    memset(&driver, 0, sizeof(driver));
    assert(kct_motor_driver_initialize(&driver, &stepper) == ESP_OK);
    // A failed enable pin must not leave a stepper running.
    fail_gpio_pin = stepper.enable_gpio_number;
    assert(kct_motor_driver_deinitialize(&driver) == ESP_FAIL);
    assert(driver.configuration_captured);
    assert(gpio_resets[stepper.step_gpio_number] == 0);
    fail_gpio_pin = GPIO_NUM_NC;
    assert(kct_motor_driver_deinitialize(&driver) == ESP_OK);
}
/// @brief Check CNC V3 shield shared-enable behavior and fault ownership.
/// @details Successful teardown leaves the shared enable pin driving the
/// disabled level; failed teardown preserves captured configuration for retry.
/// @details Fault handling must prevent step generation once a shield has
/// entered emergency stop.
static void test_cnc_safety(void) {
    // Limit checks and emergency stop must prevent queued motion
    // from reaching a disabled or faulted axis.
    kct_cnc_shield shield = {0};
    kct_cnc_shield_configuration c = {0};
    reset_mocks();
    c.shield_model = KCT_CNC_SHIELD_CNC_V3;
    c.motor_driver_model = KCT_MOTOR_DRIVER_DRV8825;
    c.shared_enable_gpio_number = 27;
    c.step_pulse_high_microseconds = 3;
    c.x_axis.axis_enabled = true;
    c.x_axis.step_gpio_number = 28;
    c.x_axis.direction_gpio_number = 29;
    c.x_axis.microstep_one_gpio_number = GPIO_NUM_NC;
    c.x_axis.microstep_two_gpio_number = GPIO_NUM_NC;
    c.x_axis.microstep_three_gpio_number = GPIO_NUM_NC;
    c.x_axis.minimum_limit_gpio_number = GPIO_NUM_NC;
    c.x_axis.maximum_limit_gpio_number = GPIO_NUM_NC;
    assert(kct_cnc_shield_initialize(&shield, &c) == ESP_OK);
    assert(kct_cnc_shield_set_motors_enabled(&shield, true) == ESP_OK);
    assert(kct_cnc_shield_deinitialize(&shield) == ESP_OK);
    assert(gpio_resets[27] == 0);
    assert(gpio_modes[27] == GPIO_MODE_OUTPUT);
    assert(gpio_levels[27] == 1);
    memset(&shield, 0, sizeof(shield));
    assert(kct_cnc_shield_initialize(&shield, &c) == ESP_OK);
    fail_gpio_pin = 27;
    assert(kct_cnc_shield_deinitialize(&shield) == ESP_FAIL);
    assert(shield.configuration_captured);
    // Reset only from previous successful teardown.
    assert(gpio_resets[28] == 1);
    fail_gpio_pin = GPIO_NUM_NC;
    assert(kct_cnc_shield_deinitialize(&shield) == ESP_OK);
}
/// @brief Enforce direction limits and latch faults before another pulse.
/// @details Pulse permission and safety checks are exercised before motion
/// reaches the driver.
static void test_guarded_cnc_motion(void)
{
    // Verify failures are latched and safe shutdown takes priority
    // over completing any outstanding step command.
    reset_mocks();

    kct_cnc_shield_configuration configuration = {0};
    configuration.shield_model = KCT_CNC_SHIELD_CNC_V3;
    configuration.motor_driver_model = KCT_MOTOR_DRIVER_A4988;
    configuration.shared_enable_gpio_number = 27;
    configuration.step_pulse_high_microseconds = 5u;
    configuration.x_axis.axis_enabled = true;
    configuration.x_axis.step_gpio_number = 28;
    configuration.x_axis.direction_gpio_number = 29;
    configuration.x_axis.minimum_limit_gpio_number = 30;
    configuration.x_axis.maximum_limit_gpio_number = 31;
    configuration.x_axis.microstep_one_gpio_number = GPIO_NUM_NC;
    configuration.x_axis.microstep_two_gpio_number = GPIO_NUM_NC;
    configuration.x_axis.microstep_three_gpio_number = GPIO_NUM_NC;
    configuration.y_axis.axis_enabled = true;
    configuration.y_axis.step_gpio_number = 32;
    configuration.y_axis.direction_gpio_number = 33;
    configuration.y_axis.minimum_limit_gpio_number = 34;
    configuration.y_axis.maximum_limit_gpio_number = 35;
    configuration.y_axis.microstep_one_gpio_number = GPIO_NUM_NC;
    configuration.y_axis.microstep_two_gpio_number = GPIO_NUM_NC;
    configuration.y_axis.microstep_three_gpio_number = GPIO_NUM_NC;

    kct_cnc_shield shield = {0};
    assert(kct_cnc_shield_initialize(&shield, &configuration) == ESP_OK);

    kct_cnc_motion motion = {0};
    assert(kct_cnc_motion_initialize(&motion, &shield) == ESP_OK);
    assert(kct_cnc_motion_pulse(&motion, KCT_CNC_AXIS_X) ==
        ESP_ERR_INVALID_STATE);
    assert(kct_cnc_motion_set_direction(&motion, KCT_CNC_AXIS_X, true) ==
        ESP_OK);
    assert(kct_cnc_motion_set_direction(&motion, KCT_CNC_AXIS_Y, true) ==
        ESP_OK);
    assert(kct_cnc_motion_arm(&motion) == ESP_OK);
    assert(kct_cnc_motion_pulse(&motion, KCT_CNC_AXIS_X) == ESP_OK);
    // The optional XY line uses integer steps and a bounded speed ramp.
    ramp_wait_count = 0u;
    assert(kct_cnc_motion_run_line_xy(&motion, 5, 3, 30u, 10u, 2u) ==
        ESP_OK);
    // Exact intervals match the former division-based triangular ramp.
    const uint32_t even_ramp[4] = {30u, 20u, 10u, 20u};
    assert(ramp_wait_count == 4u);
    for(size_t index = 0u; index < 4u; index++) {
        assert(ramp_wait_microseconds[index] == even_ramp[index]);
    }
    ramp_wait_count = 0u;
    assert(kct_cnc_motion_run_line_xy(&motion, 8, 0, 33u, 10u, 3u) ==
        ESP_OK);
    // A fractional 23/3 interval is carried exactly in both directions.
    const uint32_t fractional_ramp[7] = {
        33u, 25u, 17u, 10u, 10u, 17u, 25u
    };
    assert(ramp_wait_count == 7u);
    for(size_t index = 0u; index < 7u; index++) {
        assert(ramp_wait_microseconds[index] == fractional_ramp[index]);
    }
    assert(kct_cnc_motion_run_line_xy(&motion, -5, 0, 30u, 10u, 2u) ==
        ESP_ERR_INVALID_STATE);
    assert(kct_cnc_motion_run_line_xy(&motion, 0, 0, 30u, 10u, 2u) ==
        ESP_ERR_INVALID_ARG);
    assert(kct_cnc_motion_run_line_xy(&motion, 10001, 0, 30u, 10u, 2u) ==
        ESP_ERR_INVALID_ARG);

    // A bounded call never bypasses the individual limit-switch checks.
    // Zero interval avoids real waiting in this deterministic host test.
    assert(kct_cnc_motion_run_steps(&motion, KCT_CNC_AXIS_X, 2u, 0u) ==
        ESP_OK);
    assert(kct_cnc_motion_run_steps(&motion, KCT_CNC_AXIS_X, 0u, 0u) ==
        ESP_ERR_INVALID_ARG);
    assert(kct_cnc_motion_run_steps(&motion, KCT_CNC_AXIS_X, 10001u,
        0u) == ESP_ERR_INVALID_ARG);

    gpio_levels[31] = 1;
    assert(kct_cnc_motion_run_steps(&motion, KCT_CNC_AXIS_X, 2u, 0u) ==
        ESP_ERR_INVALID_STATE);
    assert(kct_cnc_motion_pulse(&motion, KCT_CNC_AXIS_X) ==
        ESP_ERR_INVALID_STATE);
    assert(kct_cnc_motion_get_fault(&motion));
    assert(gpio_levels[27] == 1);
    assert(kct_cnc_motion_clear_fault(&motion) == ESP_ERR_INVALID_STATE);

    gpio_levels[31] = 0;
    assert(kct_cnc_motion_clear_fault(&motion) == ESP_OK);
    assert(!kct_cnc_motion_get_fault(&motion));
    assert(kct_cnc_motion_set_direction(&motion, KCT_CNC_AXIS_X, false) ==
        ESP_OK);
    assert(kct_cnc_motion_set_direction(&motion, KCT_CNC_AXIS_Y, true) ==
        ESP_OK);
    assert(kct_cnc_motion_arm(&motion) == ESP_OK);
    assert(kct_cnc_motion_emergency_stop(&motion) == ESP_OK);
    assert(gpio_levels[27] == 1);
    assert(kct_cnc_motion_deinitialize(&motion) == ESP_OK);
    assert(kct_cnc_shield_deinitialize(&shield) == ESP_OK);
}

/// @brief Calculate TMC2208 datagram CRC using the motor driver's bit order.
/// @param bytes Datagram prefix excluding the CRC byte.
/// @param count Number of prefix bytes to process.
/// @return CRC-8 checksum using polynomial 0x07.
static uint8_t tmc_crc(const uint8_t *bytes, size_t count) {
    uint8_t crc = 0;
    for(size_t i = 0; i < count; ++i) {
        uint8_t current = bytes[i];
        for(unsigned b = 0; b < 8; ++b) {
            if(((crc >> 7u) ^ (current & 1u)) != 0u) crc =
                ((crc << 1u) ^ 0x07u);
            else crc <<= 1u;
            current >>= 1u;
        }
    }
    return crc;
}
/// @brief Validate TMC2208 UART read replies and their failure modes.
/// @details Checks a correct four-byte register value, malformed frame header
/// and single-bit CRC corruption without requiring a physical UART link.
/// @details A TMC reply with an invalid CRC or incorrect framing must never be
/// accepted as valid data.
static void test_tmc_reply(void) {
    // Compare captured serial responses with expected packet CRC
    // and reject truncated or incorrect motor-driver replies.
    // Verify a 32-bit register value is split into four ordered UART bytes.
    uint8_t write_frame[8] = {0u};
    assert(kct_motor_driver_tmc2208_create_write_frame(
        0x04u, 0x12345678u, write_frame) == ESP_OK);
    assert(write_frame[0] == 0x05u);
    assert(write_frame[1] == 0x00u);
    assert(write_frame[2] == 0x84u);
    assert(write_frame[3] == 0x12u);
    assert(write_frame[4] == 0x34u);
    assert(write_frame[5] == 0x56u);
    assert(write_frame[6] == 0x78u);
    assert(write_frame[7] == tmc_crc(write_frame, 7u));

    uint8_t frame[8] = {0x05u, 0xFFu, 0x04u, 0x12u, 0x34u, 0x56u, 0x78u, 0u};
    uint32_t value = 0;
    frame[7] = tmc_crc(frame, 7u);
    assert(kct_motor_driver_tmc2208_decode_read_frame(frame, 0x04u, &value) ==
        ESP_OK);
    assert(value == 0x12345678u);

    // Check values where signed left shifts would have undefined behaviour.
    // Recalculate the CRC so every response exercises the decoder itself.
    const uint32_t register_values[] = {
        0x00000000u,
        0x80000000u,
        0xFFFFFFFFu,
        0x12345678u
    };

    for(size_t i = 0u;
        i < sizeof(register_values) / sizeof(register_values[0]); ++i) {
        const uint32_t register_value = register_values[i];

        frame[3] = (register_value >> 24u) & 0xFFu;
        frame[4] = (register_value >> 16u) & 0xFFu;
        frame[5] = (register_value >> 8u) & 0xFFu;
        frame[6] = register_value & 0xFFu;
        frame[7] = tmc_crc(frame, 7u);

        assert(kct_motor_driver_tmc2208_decode_read_frame(
            frame, 0x04u, &value) == ESP_OK);
        assert(value == register_value);
    }

    frame[1] = 0x00u;
    frame[7] = tmc_crc(frame, 7u);
    assert(kct_motor_driver_tmc2208_decode_read_frame(frame, 0x04u, &value) ==
        ESP_ERR_INVALID_RESPONSE);
    frame[1] = 0xFFu;
    frame[7] ^= 0x01u;
    assert(kct_motor_driver_tmc2208_decode_read_frame(frame, 0x04u, &value) ==
        ESP_ERR_INVALID_CRC);
}
/// @brief Build the known JC4827W543C NV3041A QSPI pin and panel fixture.
/// @details This configuration keeps the real board's RGB565 and quad-wire
/// assignments for regressions of the hardware-verified framing path.
static kct_display_controllers_configuration sample_qspi(void) {
    kct_display_controllers_configuration c = {0};
    c.controller = KCT_DISPLAY_CONTROLLERS_CONTROLLER_NV3041A;
    // ST7796S is intentionally limited to four-wire software SPI here.
    c.bus = KCT_DISPLAY_CONTROLLERS_BUS_QSPI;
    c.chip_select_gpio_number = 45;
    c.clock_gpio_number = 47;
    c.data_gpio_number = 21;
    c.qspi_data1_gpio_number = 48;
    c.qspi_data2_gpio_number = 40;
    c.qspi_data3_gpio_number = 39;
    c.data_command_gpio_number = GPIO_NUM_NC;
    c.reset_gpio_number = GPIO_NUM_NC;
    c.panel_width_pixels = 480;
    c.panel_height_pixels = 272;
    c.qspi_clock_frequency_hertz = 20000000u;
    c.backlight_gpio_number = 1;
    c.backlight_gpio_configured = true;
    c.backlight_active_level = 1u;
    c.color_inversion_enabled = true;
    return c;
}
/// @brief Regress NV3041A initialization, data framing and failure cleanup.
/// @details Verifies 02 00 CMD 00 register headers, single-line parameter
/// writes,
/// quad RGB565 pixels, continuous chip select over DMA chunks, backlight and
/// inversion behavior, invalid pins, forbidden rotations and error unwinding.
// This test checks bus ownership as well as protocol bytes and CS framing.
/// @details Verify command versus pixel transfer modes, chip-select lifetime
/// and full resource cleanup.
static void test_qspi(void) {
    // Use the transaction decoder to check command/data framing,
    // quad-line pixel writes, buffer lifetime and CS ownership.
    reset_mocks();
    kct_display_controllers_configuration c = sample_qspi();
    kct_display_controllers d = {0};
    assert(kct_display_controllers_validate_configuration(&c) == ESP_OK);
    assert(kct_display_controllers_initialize(&d, &c) == ESP_OK);
    assert(spi_bus_owned && spi_device_owned);
    assert(spi_bus_last.mosi_io_num == 21 && spi_bus_last.miso_io_num == 48);
    assert(spi_bus_last.quadwp_io_num == 40 && spi_bus_last.quadhd_io_num ==
        39);
    assert(spi_bus_last.sclk_io_num == 47 && spi_device_last.spics_io_num ==
        45);
    assert(spi_bus_last.max_transfer_sz == KCT_QSPI_CONFIGURED_CHUNK_BYTES);
    assert(spi_device_last.command_bits == 0 && spi_device_last.clock_speed_hz
        == 20000000);
    assert(spi_header_count > 80 && spi_cs_keep_count > 80);
    // Built-in setup uses short, single-line register parameter writes.
    assert(spi_register_inline_transfers > 0);
    // NV3041A 32-bit serial commands are 02 00 CMD 00, not 02 00 00 CMD.
    assert(spi_first_cmd[0] == 0x02 && spi_first_cmd[1] == 0x00 &&
           spi_first_cmd[2] == 0xFF && spi_first_cmd[3] == 0x00);
    assert(gpio_levels[1] == 0);
    assert(spi_last_inversion == 0x21);
    assert(kct_display_controllers_set_backlight(&d, true) == ESP_OK);
    assert(gpio_levels[1] == 1);

    // The two-buffer QSPI mode starts without a caller configuration step.
    assert(d.qspi_fast_transfers_enabled);
    assert(d.qspi_dma_buffers[0] != NULL && d.qspi_dma_buffers[1] != NULL);
    assert(spi_device_last.queue_size == 2);
    const size_t queued_before = spi_queued_count;
    assert(kct_display_controllers_fill_rectangle(&d,
        0u, 0u, 79u, 79u, 0xF800u) == ESP_OK);
    assert(spi_queued_count > queued_before);
    assert(spi_pending_count == 0u);
    assert(!spi_acquired);

    // A failed queue submission still waits for every submitted transfer.
    // It must release CS, leave reusable memory owned, and allow a retry.
    spi_queue_failure_on_call = spi_queue_calls + 2u;
    const size_t queued_fault_before = spi_queued_count;
    assert(kct_display_controllers_fill_rectangle(&d,
        0u, 0u, 79u, 79u, 0xF800u) == ESP_FAIL);
    assert(spi_queued_count == queued_fault_before + 1u);
    assert(spi_pending_count == 0u && !spi_acquired);
    assert(d.qspi_fast_transfers_enabled);
    spi_queue_failure_on_call = 0u;
    assert(kct_display_controllers_fill_rectangle(&d,
        0u, 0u, 79u, 79u, 0xF800u) == ESP_OK);

    // The optional scratch buffer must be large enough and DMA-capable.
    _Alignas(4) uint8_t reusable_dma[512] = {0};
    assert(kct_display_controllers_set_qspi_scratch_buffer(&d,
        reusable_dma, 511u) == ESP_ERR_INVALID_ARG);
    incompatible_dma_buffer = reusable_dma;
    assert(kct_display_controllers_set_qspi_scratch_buffer(&d,
        reusable_dma, sizeof(reusable_dma)) == ESP_ERR_INVALID_ARG);
    incompatible_dma_buffer = NULL;
    assert(kct_display_controllers_set_qspi_scratch_buffer(&d,
        reusable_dma, sizeof(reusable_dma)) == ESP_OK);
    spi_check_color = 1;
    spi_expected_color = 0xF800u;
    int frames_before = spi_pixel_frames;
    int segments_before = spi_pixel_segments;
    size_t bytes_before = spi_pixel_bytes;
    size_t allocations_before = dma_allocations;
    size_t frees_before = dma_frees;
    assert(kct_display_controllers_fill_rectangle(&d, 0, 0, 31, 31, 0xF800u) ==
        ESP_OK);
    assert(dma_allocations == allocations_before);
    assert(dma_frees == frees_before);
    // One GRAM window gets one 0x3C frame and four 512-byte chunks, not
    // four independent headers that can restart the display address cursor.
    assert(spi_pixel_frames == frames_before + 1);
    assert(spi_pixel_segments == segments_before + 4);
    assert(spi_pixel_bytes == bytes_before + 2048u);
    assert(spi_pixel_first == 0xF800u);

    // LVGL writes several different pixel colours in a single QSPI frame.
    // An undersized source must fail before changing the address window.
    const uint16_t image_pixels[4] = {0xF800u, 0x07E0u, 0x001Fu, 0xFFFFu};
    spi_check_color = 0;
    frames_before = spi_pixel_frames;
    assert(kct_display_controllers_draw_rgb565(&d, 1u, 1u, 2u, 2u,
        image_pixels, 3u) == ESP_ERR_INVALID_SIZE);
    assert(spi_pixel_frames == frames_before);
    assert(kct_display_controllers_draw_rgb565(&d, 1u, 1u, 2u, 2u,
        image_pixels, 4u) == ESP_OK);
    assert(spi_pixel_frames == frames_before + 1);
    assert(spi_pixel_first == 0xF800u);
    spi_check_color = 1;
    spi_expected_color = 0x07E0u;
    assert(spi_memory_commands == 5);
    assert(kct_display_controllers_write_pixel(&d, 31, 31, 0x07E0u) == ESP_OK);
    assert(spi_pixel_first == 0x07E0u);
    assert(spi_memory_commands == 6);
    spi_check_color = 0;
    // Aligned wire-order input still uses the synchronous staging buffer.
    _Alignas(4) const uint8_t wire_pixels[8] = {0x12, 0x34, 0x12, 0x34,
        0x12, 0x34, 0x12, 0x34};
    spi_expected_staging_buffer = reusable_dma;
    spi_check_color = 1;
    spi_expected_color = 0x1234u;
    assert(kct_display_controllers_qspi_write_data(&d, wire_pixels,
        sizeof(wire_pixels)) == ESP_OK);
    spi_expected_staging_buffer = NULL;
    spi_check_color = 0;
    // Removing borrowed scratch restores reusable DMA buffers by default.
    assert(kct_display_controllers_set_qspi_scratch_buffer(&d,
        NULL, 0u) == ESP_OK);
    assert(d.qspi_fast_transfers_enabled);
    allocations_before = dma_allocations;
    frees_before = dma_frees;
    assert(kct_display_controllers_write_pixel(&d, 1, 1, 0x1234u) == ESP_OK);
    assert(dma_allocations == allocations_before);
    assert(dma_frees == frees_before);
    assert(kct_display_controllers_set_rotation(&d,
        KCT_DISPLAY_CONTROLLERS_ROTATION_NINETY) == ESP_ERR_NOT_SUPPORTED);
    assert(kct_display_controllers_set_rotation(&d,
        KCT_DISPLAY_CONTROLLERS_ROTATION_ONE_HUNDRED_EIGHTY) == ESP_OK);
    assert(kct_display_controllers_invert_color(&d, false) == ESP_OK &&
        spi_last_inversion == 0x20);
    assert(kct_display_controllers_deinitialize(&d) == ESP_OK);
    assert(d.qspi_scratch_buffer == NULL);
    assert(kct_display_controllers_set_qspi_scratch_buffer(&d,
        reusable_dma, sizeof(reusable_dma)) == ESP_ERR_INVALID_STATE);
    assert(!spi_bus_owned && !spi_device_owned);
    assert(gpio_levels[1] == 0);
    // A QSPI panel with both reset and backlight uses all eight GPIO slots.
    c = sample_qspi();
    c.reset_gpio_number = 38;
    assert(kct_display_controllers_initialize(&d, &c) == ESP_OK);
    assert(kct_display_controllers_deinitialize(&d) == ESP_OK);
    c = sample_qspi();
    c.qspi_data2_gpio_number = c.qspi_data1_gpio_number;
    assert(kct_display_controllers_initialize(&d, &c) == ESP_ERR_INVALID_ARG);
    c = sample_qspi();
    c.data_command_gpio_number = 4;
    assert(kct_display_controllers_initialize(&d, &c) == ESP_ERR_INVALID_ARG);
    c = sample_qspi();
    c.rotation = KCT_DISPLAY_CONTROLLERS_ROTATION_NINETY;
    assert(kct_display_controllers_initialize(&d, &c) == ESP_ERR_NOT_SUPPORTED);
    // Failure-injection cases must leave no SPI bus/device ownership behind.
    reset_mocks();
    c = sample_qspi();
    spi_error_add_device = 1;
    assert(kct_display_controllers_initialize(&d, &c) == ESP_FAIL);
    assert(!spi_bus_owned && !spi_device_owned && !d.configuration_captured);
    reset_mocks();
    spi_error_bus_initialize = 1;
    assert(kct_display_controllers_initialize(&d, &c) == ESP_FAIL);
    assert(!spi_bus_owned && !spi_device_owned && !d.configuration_captured);
    reset_mocks();
    assert(kct_display_controllers_initialize(&d, &c) == ESP_OK);
    spi_error_next_transfer = 1;
    assert(kct_display_controllers_write_pixel(&d, 0, 0, 0x1234) == ESP_FAIL);
    assert(!spi_acquired);
    assert(kct_display_controllers_deinitialize(&d) == ESP_OK);

    // Command parameters longer than tx_data must also stay single-line.
    reset_mocks();
    static const uint8_t long_register_bytes[5] = {
        0x01u, 0x02u, 0x03u, 0x04u, 0x05u
    };
    const kct_display_controllers_initialization_command long_register_command
        = {
        .command = 0xB0u,
        .data_bytes = long_register_bytes,
        .data_size = sizeof(long_register_bytes),
        .delay_after_milliseconds = 0u
    };
    c = sample_qspi();
    c.initialization_commands = &long_register_command;
    c.initialization_command_count = 1u;
    assert(kct_display_controllers_initialize(&d, &c) == ESP_OK);
    assert(spi_register_dma_transfers == 1);
    assert(kct_display_controllers_deinitialize(&d) == ESP_OK);
}

/// @brief Build an isolated ST7701S nine-bit SPI plus 16-wire RGB panel
/// fixture.
/// @details The synthetic register table and timing values are used only for
/// testing transport correctness; they are not a hardware-ready module profile.
static kct_display_controllers_configuration sample_st7701s(void) {
    static const uint8_t init_params[] = {0x12u, 0x34u};
    static const kct_display_controllers_initialization_command init[] = {
        {.command = 0xB0u, .data_bytes = init_params, .data_size = 2u}
    };
    static kct_display_controllers_rgb_configuration rgb;
    memset(&rgb, 0, sizeof(rgb));
    kct_display_controllers_configuration c = {0};
    c.controller = KCT_DISPLAY_CONTROLLERS_CONTROLLER_ST7701S;
    c.bus = KCT_DISPLAY_CONTROLLERS_BUS_RGB;
    c.chip_select_gpio_number = 12;
    c.clock_gpio_number = 13;
    c.data_gpio_number = 14;
    c.data_command_gpio_number = GPIO_NUM_NC;
    c.reset_gpio_number = GPIO_NUM_NC;
    c.panel_width_pixels = 64;
    c.panel_height_pixels = 48;
    c.initialization_commands = init;
    c.initialization_command_count = 1;
    c.clock_half_period_microseconds = 1;
    rgb.pixel_clock_hertz = 12000000;
    rgb.pclk_gpio_number = 30;
    rgb.hsync_gpio_number = 31;
    rgb.vsync_gpio_number = 32;
    rgb.de_gpio_number = 33;
    rgb.hsync_pulse_width = 1;
    rgb.vsync_pulse_width = 1;
    rgb.hsync_back_porch = 8;
    rgb.hsync_front_porch = 8;
    rgb.vsync_back_porch = 4;
    rgb.vsync_front_porch = 4;
    rgb.framebuffer_in_psram = true;
    for(int i = 0; i < 16; i++) rgb.data_gpio_numbers[i] = i+34;
    c.backlight_gpio_number = 1;
    c.backlight_gpio_configured = true;
    c.backlight_active_level = 1;
    c.rgb = &rgb;
    return c;
}

/// @brief Reject invalid QSPI hosts and malformed startup command payloads.
/// @details Validation must fail before acquiring SPI/GPIO resources for any
/// supported transport, including invalid entries later in a command table.
static void test_display_configuration_preflight(void) {
    reset_mocks();
    kct_display_controllers_configuration c = sample_qspi();
    kct_display_controllers d = {0};

    // Host zero is the documented default; 1 and 2 select SPI2 and SPI3.
    assert(kct_display_controllers_validate_configuration(&c) == ESP_OK);
    c.qspi_host = 1u;
    assert(kct_display_controllers_validate_configuration(&c) == ESP_OK);
    c.qspi_host = 2u;
    assert(kct_display_controllers_validate_configuration(&c) == ESP_OK);
    c.qspi_host = 3u;
    assert(kct_display_controllers_validate_configuration(&c) ==
        ESP_ERR_INVALID_ARG);
    assert(kct_display_controllers_initialize(&d, &c) ==
        ESP_ERR_INVALID_ARG);
    assert(!d.configuration_captured && !spi_bus_owned && !spi_device_owned);

    // CO5300 shares the QSPI host constraint, even with a valid init table.
    static const uint8_t valid_data = 0x55u;
    static const kct_display_controllers_initialization_command valid[] = {
        {.command = 0x3Au, .data_bytes = &valid_data, .data_size = 1u}
    };
    c = sample_qspi();
    c.controller = KCT_DISPLAY_CONTROLLERS_CONTROLLER_CO5300;
    c.color_inversion_enabled = false;
    c.initialization_commands = valid;
    c.initialization_command_count = 1u;
    assert(kct_display_controllers_validate_configuration(&c) == ESP_OK);
    c.qspi_host = 255u;
    assert(kct_display_controllers_validate_configuration(&c) ==
        ESP_ERR_INVALID_ARG);
    assert(kct_display_controllers_initialize(&d, &c) ==
        ESP_ERR_INVALID_ARG);
    assert(!d.configuration_captured && !spi_bus_owned && !spi_device_owned);

    // A nonzero length without payload must fail for every controller.
    // Place the malformed entry second to require validation of all entries.
    static const kct_display_controllers_initialization_command invalid[] = {
        {.command = 0x11u, .data_bytes = NULL, .data_size = 0u},
        {.command = 0x36u, .data_bytes = NULL, .data_size = 1u}
    };
    c = sample_display();
    c.initialization_commands = invalid;
    c.initialization_command_count = 2u;
    assert(kct_display_controllers_validate_configuration(&c) ==
        ESP_ERR_INVALID_ARG);
    assert(kct_display_controllers_initialize(&d, &c) ==
        ESP_ERR_INVALID_ARG);
    assert(!d.configuration_captured && !spi_bus_owned && !spi_device_owned);

    c.controller = KCT_DISPLAY_CONTROLLERS_CONTROLLER_ST7796S;
    assert(kct_display_controllers_validate_configuration(&c) ==
        ESP_ERR_INVALID_ARG);
    c.bus = KCT_DISPLAY_CONTROLLERS_BUS_HARDWARE_SPI;
    c.qspi_clock_frequency_hertz = 12000000u;
    assert(kct_display_controllers_validate_configuration(&c) ==
        ESP_ERR_INVALID_ARG);

    c = sample_qspi();
    c.initialization_commands = invalid;
    c.initialization_command_count = 2u;
    assert(kct_display_controllers_validate_configuration(&c) ==
        ESP_ERR_INVALID_ARG);

    c = sample_st7701s();
    c.initialization_commands = invalid;
    c.initialization_command_count = 2u;
    assert(kct_display_controllers_validate_configuration(&c) ==
        ESP_ERR_INVALID_ARG);
    assert(kct_display_controllers_initialize(&d, &c) ==
        ESP_ERR_INVALID_ARG);
    assert(!d.configuration_captured && !spi_bus_owned && !spi_device_owned);

    c = sample_qspi();
    c.controller = KCT_DISPLAY_CONTROLLERS_CONTROLLER_CO5300;
    c.color_inversion_enabled = false;
    c.initialization_commands = invalid;
    c.initialization_command_count = 2u;
    assert(kct_display_controllers_validate_configuration(&c) ==
        ESP_ERR_INVALID_ARG);

    // ST7262 retains its stricter one-byte, seven-bit-register constraint.
    c = sample_st7701s();
    c.controller = KCT_DISPLAY_CONTROLLERS_CONTROLLER_ST7262;
    c.initialization_commands = invalid;
    c.initialization_command_count = 2u;
    assert(kct_display_controllers_validate_configuration(&c) ==
        ESP_ERR_INVALID_ARG);

    // An empty payload with a zero byte count remains legal on ILI6485.
    c = sample_display();
    assert(kct_display_controllers_validate_configuration(&c) == ESP_OK);
}

/// @brief Validate ST7701S initialization framing and RGB panel operation.
/// @details Verifies command/data bit separation on both SPI clock edge modes,
/// RGB565 drawing, PSRAM preference, backlight and resource lifetime. Rejects
/// unsupported rotation, missing initialization table and wrong bus selection.
/// @details Decode captured nine-clock words into command/data selection and
/// payload bytes.
static void test_st7701s(void) {
    // The three-wire control link encodes command/data selection
    // as a ninth bit before RGB panel operations.
    reset_mocks();
    kct_display_controllers_configuration c = sample_st7701s();
    kct_display_controllers d = {0};
    st_spi_capture = 1;
    assert(kct_display_controllers_initialize(&d, &c) == ESP_OK);
    assert(st_spi_frames_count == 3u);
    assert(st_spi_frames[0] == 0x0B0u); // command, D/C=0
    assert(st_spi_frames[1] == 0x112u && st_spi_frames[2] == 0x134u); // D/C=1
    assert(st_panel_creations == 1 && st_panel_draws > 0);
    assert(st_panel_cfg.data_gpio_nums[0] == 34 &&
        st_panel_cfg.data_gpio_nums[15] == 49);
    assert(st_panel_cfg.flags.fb_in_psram == 1);
    // Temporary RGB settings must not be retained.
    assert(d.configuration.rgb == NULL);
    assert(gpio_levels[1] == 0);
    assert(kct_display_controllers_set_backlight(&d, true) == ESP_OK);
    assert(gpio_levels[1] == 1);
    st_expected_fill = 0x07E0u;
    st_verify_fill = 1;
    assert(kct_display_controllers_fill_rectangle(&d, 4, 3, 20, 8,
        st_expected_fill) == ESP_OK);
    st_expected_fill = 0xF800u;
    assert(kct_display_controllers_write_pixel(&d, 2, 1, st_expected_fill) ==
        ESP_OK);
    st_verify_fill = 0;
    assert(kct_display_controllers_write_command(&d, 0x2Cu) ==
        ESP_ERR_NOT_SUPPORTED);
    assert(kct_display_controllers_set_address_window(&d, 0, 0, 3, 3) ==
        ESP_ERR_NOT_SUPPORTED);
    assert(kct_display_controllers_set_rotation(&d,
        KCT_DISPLAY_CONTROLLERS_ROTATION_NINETY) == ESP_ERR_NOT_SUPPORTED);
    assert(kct_display_controllers_deinitialize(&d) == ESP_OK);
    assert(st_panel_deletes == 1 && !st_panel.active && gpio_levels[1] == 0);
    // Repeat initialization using the opposite data-sampling clock edge.
    st_spi_capture = 0;
    reset_mocks();
    c = sample_st7701s();
    c.st7701s_spi_falling_edge = true;
    st_spi_falling = 1;
    st_spi_capture = 1;
    assert(kct_display_controllers_initialize(&d, &c) == ESP_OK);
    assert(st_spi_frames_count == 3u && st_spi_frames[0] == 0x0B0u &&
           st_spi_frames[1] == 0x112u && st_spi_frames[2] == 0x134u);
    assert(kct_display_controllers_deinitialize(&d) == ESP_OK);
    st_spi_capture = 0;
    c = sample_st7701s();
    kct_display_controllers_rgb_configuration invalid_rgb = *c.rgb;
    invalid_rgb.data_gpio_numbers[15] = invalid_rgb.data_gpio_numbers[0];
    c.rgb = &invalid_rgb;
    assert(kct_display_controllers_initialize(&d, &c) == ESP_ERR_INVALID_ARG);
    c = sample_st7701s();
    c.rgb = NULL;
    assert(kct_display_controllers_initialize(&d, &c) == ESP_ERR_INVALID_ARG);
    c = sample_st7701s();
    c.initialization_command_count = 0;
    assert(kct_display_controllers_initialize(&d, &c) == ESP_ERR_NOT_SUPPORTED);
    c = sample_st7701s();
    c.rotation = KCT_DISPLAY_CONTROLLERS_ROTATION_ONE_HUNDRED_EIGHTY;
    assert(kct_display_controllers_initialize(&d, &c) == ESP_ERR_NOT_SUPPORTED);
    c = sample_st7701s();
    c.bus = KCT_DISPLAY_CONTROLLERS_BUS_SOFTWARE_SPI;
    assert(kct_display_controllers_initialize(&d, &c) == ESP_ERR_NOT_SUPPORTED);
}

/// @brief A large RGB fill uses one direct submission and no scratch memory.
static void test_st7701s_direct_fill(void)
{
    reset_mocks();
    kct_display_controllers_configuration configuration = sample_st7701s();
    configuration.panel_width_pixels = 640u;
    configuration.panel_height_pixels = 16u;
    kct_display_controllers display = {0};
    assert(kct_display_controllers_initialize(&display, &configuration) ==
        ESP_OK);
    assert(st_panel_draws == 1 && st_direct_draws == 1u);
    assert(st_total_draw_pixel_count == 640u * 16u);
    assert(adaptive_last_allocation == 0u);
    st_expected_fill = 0xA55Au;
    st_verify_fill = 1;
    st_total_draw_pixel_count = 0u;
    assert(kct_display_controllers_fill_rectangle(&display, 0u, 0u,
        639u, 15u, st_expected_fill) == ESP_OK);
    assert(st_panel_draws == 2 && st_direct_draws == 2u);
    assert(st_total_draw_pixel_count == 640u * 16u);
    assert(adaptive_last_allocation == 0u);
    st_verify_fill = 0;
    assert(kct_display_controllers_deinitialize(&display) == ESP_OK);
}

/// @brief Verify adaptive QSPI transfers keep one frame and safe buffer sizes.
/// @details Both a fragmented heap and an allocator that rejects large chunks
/// must trigger smaller DMA blocks, without losing the RAMWR stream.
/// @details Force fragmented and scarce DMA memory to validate chunk-size
/// fallback and buffer lifetime.
static void test_qspi_adaptive_memory(void)
{
    // Restrict DMA space and inject queue failures to verify
    // buffer size fallback and error-path resource release.
    reset_mocks();
    kct_display_controllers_configuration configuration = sample_qspi();
    kct_display_controllers display = {0};
    assert(kct_display_controllers_initialize(&display, &configuration) ==
        ESP_OK);
    // Exercise the original adaptive single-buffer fallback separately.
    assert(kct_display_controllers_set_fast_qspi_transfers(&display, false)
        == ESP_OK);

    adaptive_dma_free = 2250u;
    adaptive_dma_largest = 128u;
    const size_t starting_allocations = dma_allocations;
    const size_t starting_frees = dma_frees;
    const int starting_frames = spi_pixel_frames;
    const size_t starting_bytes = spi_pixel_bytes;
    assert(kct_display_controllers_fill_rectangle(&display,
        0u, 0u, 31u, 31u, 0x27F0u) == ESP_OK);
    assert(adaptive_last_allocation == 128u);
    assert(spi_pixel_frames == starting_frames + 1);
    assert(spi_pixel_bytes == starting_bytes + 2048u);
    assert(dma_allocations == starting_allocations + 1u);
    assert(dma_frees == starting_frees + 1u);

    // Heap statistics can be optimistic: fall back when malloc rejects 512.
    adaptive_dma_free = 16000u;
    adaptive_dma_largest = 16000u;
    adaptive_fail_above = 64u;
    const size_t before = dma_allocations;
    const size_t freed = dma_frees;
    assert(kct_display_controllers_fill_rectangle(&display,
        0u, 0u, 31u, 31u, 0x2468u) == ESP_OK);
    assert(adaptive_last_allocation == 64u);
    // Retry from a larger preferred block down to the valid 64 bytes.
    size_t preferred = KCT_QSPI_CONFIGURED_CHUNK_BYTES < 2048u ?
        KCT_QSPI_CONFIGURED_CHUNK_BYTES : 2048u;
    size_t attempts = 1u;
    while(preferred > 64u) {
        preferred /= 2u;
        attempts++;
    }
    assert(dma_allocations == before + attempts);
    assert(dma_frees == freed + 1u);

    // Do not fall back to four-byte chunks for a large screen transfer.
    // A small update can still use the older four-byte minimum.
    adaptive_fail_above = 32u;
    const int before_large_failure = spi_pixel_frames;
    assert(kct_display_controllers_fill_rectangle(&display,
        0u, 0u, 31u, 31u, 0xABCDu) == ESP_ERR_NO_MEM);
    assert(spi_pixel_frames == before_large_failure);
    assert(kct_display_controllers_qspi_fill_pixels(&display, 0xABCDu, 1u) ==
        ESP_OK);
    assert(adaptive_last_allocation == 4u);
    adaptive_fail_above = SIZE_MAX;

    // The configured DMA block size controls the transaction count.
    // Verify that it holds chip select for the complete pixel stream.
    adaptive_dma_free = 65536u;
    adaptive_dma_largest = 8192u;
    static uint16_t large_pixels[4096] = {0};
    const int before_segments = spi_pixel_segments;
    const int before_frames = spi_pixel_frames;
    assert(kct_display_controllers_qspi_write_rgb565(&display,
        large_pixels, 4096u) == ESP_OK);
    const size_t capacity = KCT_QSPI_CONFIGURED_CHUNK_BYTES < 8192u ?
        KCT_QSPI_CONFIGURED_CHUNK_BYTES : 8192u;
    assert(adaptive_last_allocation == capacity);
    assert(spi_pixel_segments == before_segments +
        (int)((8192u + capacity - 1u) / capacity));
    assert(spi_pixel_frames == before_frames + 1);
    assert(!spi_acquired);

    // Memory pressure still falls back to half capacity instead of failing.
    adaptive_fail_above = capacity / 2u;
    const int fallback_segments = spi_pixel_segments;
    const int fallback_frames = spi_pixel_frames;
    assert(kct_display_controllers_qspi_write_rgb565(&display,
        large_pixels, 4096u) == ESP_OK);
    assert(adaptive_last_allocation == capacity / 2u);
    assert(spi_pixel_segments == fallback_segments +
        (int)((8192u + capacity / 2u - 1u) / (capacity / 2u)));
    assert(spi_pixel_frames == fallback_frames + 1);
    assert(!spi_acquired);
    adaptive_fail_above = SIZE_MAX;

    adaptive_dma_free = 2049u;
    adaptive_dma_largest = 512u;
    const int frames = spi_pixel_frames;
    const int headers = spi_header_count;
    assert(kct_display_controllers_qspi_fill_pixels(&display, 0x1234u, 1u)
        == ESP_ERR_NO_MEM);
    assert(spi_pixel_frames == frames);
    assert(spi_header_count == headers);
    assert(!spi_acquired);

    // Longer command parameters must be allocated BEFORE sending a header.
    adaptive_dma_free = 16000u;
    adaptive_fail_above = 4u;
    const uint8_t params[12] = {1u, 2u, 3u, 4u, 5u, 6u,
        7u, 8u, 9u, 10u, 11u, 12u};
    const int before_command = spi_header_count;
    assert(kct_display_controllers_qspi_write_command(&display, 0x56u,
        params, sizeof(params)) == ESP_ERR_NO_MEM);
    assert(spi_header_count == before_command);
    assert(!spi_acquired);
    adaptive_fail_above = SIZE_MAX;
    adaptive_dma_free = 2050u;
    assert(kct_display_controllers_qspi_write_command(&display, 0x56u,
        params, sizeof(params)) == ESP_ERR_NO_MEM);
    assert(spi_header_count == before_command);
    adaptive_dma_free = 16000u;
    const int dma_before = spi_register_dma_transfers;
    assert(kct_display_controllers_qspi_write_command(&display, 0x56u,
        params, sizeof(params)) == ESP_OK);
    assert(spi_register_dma_transfers == dma_before + 1);
    assert(!spi_acquired);
    // Reuse owned DMA memory even when no new allocation can succeed.
    adaptive_dma_free = 65536u;
    adaptive_dma_largest = 8192u;
    assert(kct_display_controllers_set_fast_qspi_transfers(&display, true)
        == ESP_OK);
    adaptive_dma_free = 0u;
    adaptive_fail_above = 0u;
    const size_t reuse_allocations = dma_allocations;
    const size_t reuse_frees = dma_frees;
    assert(kct_display_controllers_qspi_write_command(&display, 0x56u,
        params, sizeof(params)) == ESP_OK);
    assert(memcmp(display.qspi_dma_buffers[0], params, sizeof(params)) == 0);
    assert(dma_allocations == reuse_allocations && dma_frees == reuse_frees);
    assert(!spi_acquired);
    spi_error_next_transfer = 1;
    assert(kct_display_controllers_qspi_write_command(&display, 0x56u,
        params, sizeof(params)) == ESP_FAIL);
    assert(dma_allocations == reuse_allocations && dma_frees == reuse_frees);
    assert(!spi_acquired);

    // An undersized owned buffer must not be overrun by a register write.
    assert(kct_display_controllers_set_fast_qspi_transfers(&display, false)
        == ESP_OK);
    adaptive_dma_free = 65536u;
    adaptive_dma_largest = 256u;
    adaptive_fail_above = SIZE_MAX;
    assert(kct_display_controllers_set_fast_qspi_transfers(&display, true)
        == ESP_OK);
    assert(display.qspi_dma_capacity_bytes == 256u);
    if(KCT_QSPI_CONFIGURED_CHUNK_BYTES >= 300u) {
        const uint8_t large_params[300] = {0xABu};
        adaptive_dma_largest = 8192u;
        const size_t prior_allocations = dma_allocations;
        const size_t prior_frees = dma_frees;
        assert(kct_display_controllers_qspi_write_command(&display, 0x56u,
            large_params, sizeof(large_params)) == ESP_OK);
        assert(dma_allocations == prior_allocations + 1u);
        assert(dma_frees == prior_frees + 1u);
        assert(!spi_acquired);
    }

    // Caller-owned scratch must never be freed by a register transfer.
    static _Alignas(4) uint8_t scratch[512];
    assert(kct_display_controllers_set_qspi_scratch_buffer(&display,
        scratch, sizeof(scratch)) == ESP_OK);
    const size_t scratch_frees = dma_frees;
    const size_t scratch_allocations = dma_allocations;
    adaptive_dma_free = 0u;
    adaptive_fail_above = 0u;
    assert(kct_display_controllers_qspi_write_command(&display, 0x56u,
        params, sizeof(params)) == ESP_OK);
    assert(memcmp(scratch, params, sizeof(params)) == 0);
    assert(dma_allocations == scratch_allocations && dma_frees == scratch_frees);
    assert(!spi_acquired);
    adaptive_dma_free = 65536u;
    adaptive_fail_above = SIZE_MAX;
    assert(kct_display_controllers_set_qspi_scratch_buffer(&display,
        NULL, 0u) == ESP_OK);
    assert(kct_display_controllers_deinitialize(&display) == ESP_OK);
}

/// @brief Direct RGB is allocation-free and its lease excludes other writers.
static void test_rgb_direct_memory(void)
{
    reset_mocks();
    kct_display_controllers_configuration configuration = sample_st7701s();
    kct_display_controllers display = {0};
    // There is no staged fallback if driver framebuffer acquisition fails.
    st_framebuffer_unavailable = true;
    assert(kct_display_controllers_initialize(&display, &configuration) ==
        ESP_ERR_NOT_SUPPORTED);
    assert(st_panel_creations == 1 && st_panel_deletes == 1);
    assert(st_panel_draws == 0 && st_framebuffer == NULL);
    assert(adaptive_last_allocation == 0u);
    st_framebuffer_unavailable = false;
    assert(kct_display_controllers_initialize(&display, &configuration) ==
        ESP_OK);
    adaptive_general_free = 0u;
    adaptive_general_largest = 0u;
    adaptive_fail_above = 0u;
    st_expected_fill = 0x09F1u;
    st_verify_fill = 1;
    assert(kct_display_controllers_fill_rectangle(&display,
        2u, 3u, 21u, 12u, st_expected_fill) == ESP_OK);
    assert(st_framebuffer[3u * 64u + 1u] == 0u);
    assert(st_framebuffer[3u * 64u + 22u] == 0u);
    assert(adaptive_last_allocation == 0u);
    st_verify_fill = 0;
    uint16_t *pixels = NULL;
    size_t bytes = 0u;
    assert(kct_display_controllers_rgb_acquire_framebuffer(&display,
        &pixels, &bytes) == ESP_OK);
    assert(pixels == st_framebuffer && bytes == 64u * 48u * 2u);
    uint16_t *other = pixels;
    size_t other_bytes = bytes;
    assert(kct_display_controllers_rgb_acquire_framebuffer(&display,
        &other, &other_bytes) == ESP_ERR_INVALID_STATE);
    assert(other == NULL && other_bytes == 0u);
    assert(kct_display_controllers_write_pixel(&display, 1u, 1u, 0u) ==
        ESP_ERR_INVALID_STATE);
    assert(kct_display_controllers_fill_rectangle(&display, 0u, 0u,
        1u, 1u, 0u) == ESP_ERR_INVALID_STATE);
    assert(kct_display_controllers_draw_rgb565(&display, 0u, 0u,
        0u, 0u, pixels, 1u) == ESP_ERR_INVALID_STATE);
    assert(kct_display_controllers_set_rotation(&display,
        KCT_DISPLAY_CONTROLLERS_ROTATION_ZERO) == ESP_ERR_INVALID_STATE);
    assert(kct_display_controllers_deinitialize(&display) ==
        ESP_ERR_INVALID_STATE);
    assert(display.initialized && st_framebuffer != NULL);
    pixels[64u + 5u] = 0xF800u;
    const unsigned direct_before = st_direct_draws;
    assert(kct_display_controllers_rgb_flush_framebuffer(&display,
        pixels, 5u, 1u, 5u, 1u) == ESP_OK);
    assert(st_direct_draws == direct_before + 1u);
    assert(st_framebuffer[64u + 5u] == 0xF800u);
    assert(kct_display_controllers_rgb_flush_framebuffer(&display,
        pixels + 1u, 5u, 1u, 5u, 1u) == ESP_ERR_INVALID_ARG);
    assert(kct_display_controllers_rgb_flush_framebuffer(&display,
        pixels, 5u, 1u, 64u, 1u) == ESP_ERR_INVALID_ARG);
    st_draw_error = ESP_FAIL;
    assert(kct_display_controllers_rgb_flush_framebuffer(&display,
        pixels, 5u, 1u, 5u, 1u) == ESP_FAIL);
    st_draw_error = ESP_OK;
    assert(kct_display_controllers_rgb_release_framebuffer(&display,
        pixels + 1u) == ESP_ERR_INVALID_ARG);
    assert(kct_display_controllers_rgb_release_framebuffer(&display,
        pixels) == ESP_OK);
    assert(kct_display_controllers_rgb_flush_framebuffer(&display,
        pixels, 5u, 1u, 5u, 1u) == ESP_ERR_INVALID_STATE);
    const uint16_t bitmap[] = {1u, 2u, 3u, 4u};
    assert(kct_display_controllers_draw_rgb565(&display, 10u, 10u,
        11u, 11u, bitmap, 4u) == ESP_OK);
    assert(pixels[10u*64u+10u] == 1u && pixels[10u*64u+11u] == 2u);
    assert(pixels[11u*64u+10u] == 3u && pixels[11u*64u+11u] == 4u);
    assert(kct_display_controllers_deinitialize(&display) == ESP_OK);
    assert(st_framebuffer == NULL && display.rgb_framebuffer == NULL);
}

/// @brief Validate ST7796S four-wire software SPI drawing and panel rotations.
/// @details Exercises the default initialization path, all four orientations,
/// active dimensions and bounds, inversion, and unsupported QSPI/RGB buses.
/// @details Keep the existing bit-banged SPI mode distinct from the hardware
/// SPI4 option.
static void test_st7796s(void) {
    // Check the single-line and four-pin controller paths
    // against expected register and pixel command sequences.
    reset_mocks();
    kct_display_controllers_configuration c = sample_display();
    kct_display_controllers d = {0};
    c.controller = KCT_DISPLAY_CONTROLLERS_CONTROLLER_ST7796S;
    c.initialization_commands = NULL;
    c.initialization_command_count = 0u;
    c.panel_width_pixels = 30u;
    c.panel_height_pixels = 60u;
    c.color_inversion_enabled = true;
    assert(kct_display_controllers_initialize(&d, &c) == ESP_OK);
    assert(d.active_width_pixels == 30u && d.active_height_pixels == 60u);
    assert(kct_display_controllers_write_pixel(&d, 5u, 5u, 0xF800u) == ESP_OK);
    assert(kct_display_controllers_fill_rectangle(&d, 1u, 1u, 2u, 3u,
        0x07E0u) == ESP_OK);
    assert(kct_display_controllers_set_rotation(&d,
        KCT_DISPLAY_CONTROLLERS_ROTATION_NINETY) == ESP_OK);
    assert(d.active_width_pixels == 60u && d.active_height_pixels == 30u);
    assert(kct_display_controllers_write_pixel(&d, 59u, 29u, 0x001Fu) ==
        ESP_OK);
    assert(kct_display_controllers_write_pixel(&d, 60u, 29u, 0x001Fu) ==
        ESP_ERR_INVALID_ARG);
    assert(kct_display_controllers_set_rotation(&d,
        KCT_DISPLAY_CONTROLLERS_ROTATION_TWO_HUNDRED_SEVENTY) == ESP_OK);
    assert(kct_display_controllers_set_rotation(&d,
        KCT_DISPLAY_CONTROLLERS_ROTATION_ONE_HUNDRED_EIGHTY) == ESP_OK);
    assert(kct_display_controllers_invert_color(&d, false) == ESP_OK);
    assert(kct_display_controllers_deinitialize(&d) == ESP_OK);
    c.bus = KCT_DISPLAY_CONTROLLERS_BUS_QSPI;
    assert(kct_display_controllers_initialize(&d, &c) == ESP_ERR_NOT_SUPPORTED);
    c.bus = KCT_DISPLAY_CONTROLLERS_BUS_RGB;
    assert(kct_display_controllers_initialize(&d, &c) == ESP_ERR_NOT_SUPPORTED);
}

/// @brief Verify ST7262's sixteen-clock register write and RGB scanout.
/// @details Unlike ST7701S, the first eight bits are RW=0 + A6..A0, then
/// exactly one data byte. A 9-bit framing regression must fail this test.
/// @details A register transfer is one 16-clock word, not ST7701S nine-bit
/// command/data framing.
static void test_st7262(void) {
    // Verify RGB panel geometry, colour format and lifecycle
    // without requesting impossible display buffers.
    reset_mocks();
    static const uint8_t register_value = 0x2Au;
    static const kct_display_controllers_initialization_command init[] = {
        {.command = 0x17u, .data_bytes = &register_value, .data_size = 1u,
         .delay_after_milliseconds = 0u}
    };
    kct_display_controllers_configuration c = sample_st7701s();
    kct_display_controllers d = {0};
    c.controller = KCT_DISPLAY_CONTROLLERS_CONTROLLER_ST7262;
    c.initialization_commands = init;
    c.initialization_command_count = 1u;
    c.color_inversion_enabled = false;
    st_spi_frame_bits = 16u;
    st_spi_capture = 1;
    assert(kct_display_controllers_validate_configuration(&c) == ESP_OK);
    assert(kct_display_controllers_initialize(&d, &c) == ESP_OK);
    assert(st_spi_frames_count == 1u && st_spi_frames[0] == 0x172Au);
    assert(st_panel_creations == 1 && st_panel_draws > 0);
    assert(kct_display_controllers_write_pixel(&d, 3u, 4u, 0x1234u) == ESP_OK);
    assert(kct_display_controllers_set_rotation(&d,
        KCT_DISPLAY_CONTROLLERS_ROTATION_NINETY)
           == ESP_ERR_NOT_SUPPORTED);
    assert(kct_display_controllers_deinitialize(&d) == ESP_OK);
    st_spi_capture = 0;
    st_spi_frame_bits = 9u;
    c.initialization_command_count = 0u;
    assert(kct_display_controllers_initialize(&d, &c) == ESP_ERR_NOT_SUPPORTED);
    c.initialization_command_count = 1u;
    c.bus = KCT_DISPLAY_CONTROLLERS_BUS_QSPI;
    assert(kct_display_controllers_initialize(&d, &c) == ESP_ERR_NOT_SUPPORTED);
    c.bus = KCT_DISPLAY_CONTROLLERS_BUS_RGB;
    c.color_inversion_enabled = true;
    assert(kct_display_controllers_initialize(&d, &c) == ESP_ERR_NOT_SUPPORTED);
    c.color_inversion_enabled = false;
    static const kct_display_controllers_initialization_command invalid[] = {
        {.command = 0x80u, .data_bytes = &register_value, .data_size = 1u}
    };
    c.initialization_commands = invalid;
    assert(kct_display_controllers_initialize(&d, &c) == ESP_ERR_INVALID_ARG);
}

/// @brief Verify CO5300 QSPI power-table commands and 0x2C RGB565 prefix.
/// @details Its register parameters remain single-line; pixel payloads use
/// the QIO lane mode under one chip-select assertion.
/// @details QIO pixel payloads need their controller-specific memory-write
/// prefix.
static void test_co5300(void) {
    // Assert CO5300 command framing and inversion handling
    // independently of any other QSPI controller.
    reset_mocks();
    static const uint8_t pixel_format = 0x55u;
    static const kct_display_controllers_initialization_command init[] = {
        {.command = 0x3Au, .data_bytes = &pixel_format, .data_size = 1u}
    };
    kct_display_controllers_configuration c = sample_qspi();
    kct_display_controllers d = {0};
    c.controller = KCT_DISPLAY_CONTROLLERS_CONTROLLER_CO5300;
    c.color_inversion_enabled = false;
    c.initialization_commands = init;
    c.initialization_command_count = 1u;
    assert(kct_display_controllers_validate_configuration(&c) == ESP_OK);
    assert(kct_display_controllers_initialize(&d, &c) == ESP_OK);
    assert(spi_header_count == 1u && spi_last_cmd[0] == 0x02u &&
           spi_last_cmd[2] == 0x3Au && spi_register_inline_transfers == 1);
    spi_check_color = 1;
    spi_expected_color = 0xABCDu;
    assert(kct_display_controllers_fill_rectangle(&d, 0u, 0u, 39u, 19u,
        0xABCDu) == ESP_OK);
    assert(spi_pixel_frames == 1 && spi_pixel_segments > 1);
    assert(spi_last_cmd[0] == 0x32u && spi_last_cmd[2] == 0x2Cu);
    assert(kct_display_controllers_write_pixel(&d, 7u, 8u, 0xABCDu) == ESP_OK);
    assert(spi_pixel_frames == 2);
    assert(kct_display_controllers_set_rotation(&d,
        KCT_DISPLAY_CONTROLLERS_ROTATION_NINETY)
           == ESP_ERR_NOT_SUPPORTED);
    assert(kct_display_controllers_invert_color(&d, true) ==
        ESP_ERR_NOT_SUPPORTED);
    assert(kct_display_controllers_deinitialize(&d) == ESP_OK);
    assert(!spi_bus_owned && !spi_device_owned);
    c.initialization_command_count = 0u;
    assert(kct_display_controllers_initialize(&d, &c) == ESP_ERR_NOT_SUPPORTED);
    c.initialization_command_count = 1u;
    c.bus = KCT_DISPLAY_CONTROLLERS_BUS_SOFTWARE_SPI;
    assert(kct_display_controllers_initialize(&d, &c) == ESP_ERR_NOT_SUPPORTED);
}

/// @brief Test the ST7796S hardware SPI option, data framing and cleanup.
/// @details Validate bus host selection, RGB565 byte counts and teardown after
/// bus or transfer faults.
static void test_four_pin_spi(void)
{
    // Four-wire SPI uses a data/command GPIO, not quad data
    // pins; assert pixel payloads and unwind failures separately.
    reset_mocks();
    kct_display_controllers_configuration configuration = {0};
    configuration.controller = KCT_DISPLAY_CONTROLLERS_CONTROLLER_ST7796S;
    configuration.bus = KCT_DISPLAY_CONTROLLERS_BUS_HARDWARE_SPI;
    configuration.chip_select_gpio_number = 17;
    configuration.clock_gpio_number = 18;
    configuration.data_gpio_number = 19;
    configuration.data_command_gpio_number = 5;
    configuration.reset_gpio_number = GPIO_NUM_NC;
    configuration.panel_width_pixels = 32u;
    configuration.panel_height_pixels = 24u;
    configuration.qspi_clock_frequency_hertz = 12000000u;
    configuration.qspi_host = 2u;
    assert(kct_display_controllers_validate_configuration(&configuration) ==
        ESP_OK);

    // A four-pin display does not need MISO or the three extra QSPI pins.
    kct_display_controllers display = {0};
    assert(kct_display_controllers_initialize(&display, &configuration) ==
        ESP_OK);
    assert(spi_selected_host == SPI3_HOST);
    assert(spi_bus_last.mosi_io_num == 19);
    assert(spi_bus_last.miso_io_num == -1);
    assert(spi_bus_last.quadwp_io_num == -1);
    assert(spi_bus_last.quadhd_io_num == -1);
    assert(spi_device_last.spics_io_num == 17);
    assert(spi_device_last.clock_speed_hz == 12000000);
    assert(spi_four_pin_commands > 0);
    assert(spi_four_pin_bytes > 0);
    assert(spi_four_pin_cs_continued > 0);
    assert(spi_bus_owned && spi_device_owned);
    const int before = spi_four_pin_pixel_bytes;
    assert(kct_display_controllers_fill_rectangle(&display,
        0u, 0u, 31u, 23u, 0xA55Au) == ESP_OK);
    assert(spi_four_pin_pixel_bytes == before + 32 * 24 * 2);
    const size_t reuse_allocations = dma_allocations;
    const uint16_t serial_image[4] = {0xF800u, 0x07E0u, 0x001Fu, 0xFFFFu};
    assert(kct_display_controllers_draw_rgb565(&display, 0u, 0u, 1u, 1u,
        serial_image, 4u) == ESP_OK);
    assert(spi_four_pin_pixel_bytes == before + 32 * 24 * 2 + 8);
    assert(dma_allocations == reuse_allocations);
    const uint8_t expected_wire[8] = {0xF8, 0, 0x07, 0xE0,
        0, 0x1F, 0xFF, 0xFF};
    assert(memcmp(spi_four_pin_last_pixels, expected_wire, 8u) == 0);
    _Alignas(4) const uint8_t wire_pixels[8] = {0xF8, 0, 0x07, 0xE0,
        0, 0x1F, 0xFF, 0xFF};
    assert(display.qspi_dma_buffers[0] != NULL);
    spi_expected_staging_buffer = display.qspi_dma_buffers[0];
    assert(kct_display_controllers_spi_write_data(&display, wire_pixels,
        sizeof(wire_pixels)) == ESP_OK);
    spi_expected_staging_buffer = NULL;
    assert(memcmp(spi_four_pin_last_pixels, wire_pixels, sizeof(wire_pixels)) == 0);
    assert(kct_display_controllers_deinitialize(&display) == ESP_OK);
    assert(!spi_bus_owned && !spi_device_owned);

    // Invalid pins and impossible clock settings must fail before any claim.
    configuration.qspi_clock_frequency_hertz = 0u;
    assert(kct_display_controllers_validate_configuration(&configuration) ==
        ESP_ERR_INVALID_ARG);
    configuration.qspi_clock_frequency_hertz = 12000000u;
    configuration.data_command_gpio_number = 17;
    assert(kct_display_controllers_validate_configuration(&configuration) ==
        ESP_ERR_INVALID_ARG);
    configuration.data_command_gpio_number = 5;

    reset_mocks();
    spi_error_add_device = 1;
    assert(kct_display_controllers_initialize(&display, &configuration) ==
        ESP_FAIL);
    assert(!spi_bus_owned && !spi_device_owned);
    spi_error_add_device = 0;

    reset_mocks();
    assert(kct_display_controllers_initialize(&display, &configuration) ==
        ESP_OK);
    spi_error_next_transfer = 1;
    assert(kct_display_controllers_fill_rectangle(&display,
        0u, 0u, 1u, 1u, 0x1234u) == ESP_FAIL);
    assert(!spi_acquired);
    assert(kct_display_controllers_deinitialize(&display) == ESP_OK);

    // Severe pressure fails safely before any new drawing command is sent.
    reset_mocks();
    assert(kct_display_controllers_initialize(&display, &configuration) ==
        ESP_OK);
    adaptive_dma_free = 2050u;
    const int command_count = spi_four_pin_commands;
    uint8_t long_data[1024] = {0};
    assert(kct_display_controllers_spi_write_command(&display, 0x2Cu,
        long_data, sizeof(long_data)) == ESP_ERR_NO_MEM);
    assert(spi_four_pin_commands == command_count);
    assert(kct_display_controllers_deinitialize(&display) == ESP_OK);
}

/// @brief Execute all host-side display, motor and CNC regression groups.
/// @return Zero if all assertions pass; an assertion failure aborts the run.
// The order below keeps hardware fixtures independent via reset_mocks().
/// @details Reset shared state between controller families to keep framing and
/// allocation failures local.
static void test_qspi_native_async(void)
{
    reset_mocks();
    kct_display_controllers_configuration c = sample_qspi();
    kct_display_controllers d = {0};
    _Alignas(4) uint8_t pixels[8] = {0xF8u, 0u, 0u, 0x1Fu, 0u, 0u, 0u, 0u};
    assert(kct_display_controllers_initialize(&d, &c) == ESP_OK);
    kct_display_controllers_transfer transfer = {0};
    bool pending = true;
    assert(kct_display_controllers_transfer_is_pending(&d, &pending) == ESP_OK && !pending);
    if(!KCT_DISPLAY_NATIVE_ASYNC) {
        assert(kct_display_controllers_transfer_submit(&d, 0, 0, 1, 1, pixels, 8, &transfer) ==
            ESP_ERR_NOT_SUPPORTED);
        assert(kct_display_controllers_deinitialize(&d) == ESP_OK);
        return;
    }
    assert(kct_display_controllers_transfer_submit(&d, 0, 0, 1, 1, pixels, 4, &transfer) ==
        ESP_ERR_INVALID_SIZE);
    assert(kct_display_controllers_transfer_submit(&d, 0, 0, 1, 0, pixels + 1, 4, &transfer) ==
        ESP_ERR_INVALID_ARG);
    incompatible_dma_buffer = pixels;
    assert(kct_display_controllers_transfer_submit(&d, 0, 0, 1, 1, pixels, 8, &transfer) ==
        ESP_ERR_INVALID_ARG);
    incompatible_dma_buffer = NULL;
    assert(kct_display_controllers_transfer_submit(&d, 0, 0, 0, 0, pixels, 2, &transfer) ==
        ESP_ERR_INVALID_SIZE);
    spi_queue_failure_on_call = spi_queue_calls + 1u;
    assert(kct_display_controllers_transfer_submit(&d, 0, 0, 1, 1, pixels, 8, &transfer) ==
        ESP_FAIL);
    assert(d.async_transfer == NULL && !spi_acquired && spi_pending_count == 0u);
    spi_queue_failure_on_call = 0u;
    assert(kct_display_controllers_transfer_submit(&d, 0, 0, 1, 1, pixels, 8, &transfer) ==
        ESP_OK);
    assert(spi_pending_count == 1u && !spi_acquired);
    assert(transfer.transaction.base.tx_buffer == pixels);
    assert(transfer.transaction.base.addr == 0x003C00u);
    assert(kct_display_controllers_set_fast_qspi_transfers(&d, false) == ESP_ERR_INVALID_STATE);
    assert(kct_display_controllers_transfer_is_pending(&d, &pending) == ESP_OK && pending);
    assert(kct_display_controllers_transfer_submit(&d, 0, 0, 1, 1, pixels, 8, &transfer) ==
        ESP_ERR_INVALID_STATE);
    assert(kct_display_controllers_write_command(&d, 0x2Cu) == ESP_ERR_INVALID_STATE);
    assert(kct_display_controllers_deinitialize(&d) == ESP_ERR_INVALID_STATE);
    assert(kct_display_controllers_transfer_wait(&d, 0u) == ESP_ERR_TIMEOUT);
    assert(kct_display_controllers_transfer_is_pending(&d, &pending) == ESP_OK && pending);
    assert(kct_display_controllers_transfer_cancel(&d, portMAX_DELAY) == ESP_OK);
    assert(kct_display_controllers_transfer_is_pending(&d, &pending) == ESP_OK && !pending);
    assert(spi_pending_count == 0u);
    assert(kct_display_controllers_write_pixel(&d, 0, 0, 0xF800u) == ESP_OK);
    assert(kct_display_controllers_deinitialize(&d) == ESP_OK);

    // The CO5300 uses RAMWR rather than the NV3041A continuation command.
    static const uint8_t pixel_format = 0x55u;
    static const kct_display_controllers_initialization_command init[] = {
        {.command = 0x3Au, .data_bytes = &pixel_format, .data_size = 1u}
    };
    reset_mocks();
    c.controller = KCT_DISPLAY_CONTROLLERS_CONTROLLER_CO5300;
    c.color_inversion_enabled = false;
    c.initialization_commands = init;
    c.initialization_command_count = 1u;
    assert(kct_display_controllers_initialize(&d, &c) == ESP_OK);
    assert(kct_display_controllers_transfer_submit(&d, 0, 0, 1, 1, pixels, 8, &transfer) ==
        ESP_OK);
    assert(transfer.transaction.base.addr == 0x002C00u);
    assert(kct_display_controllers_transfer_wait(&d, portMAX_DELAY) == ESP_OK);
    assert(kct_display_controllers_deinitialize(&d) == ESP_OK);
}

static void test_spi_native_async(void)
{
    reset_mocks();
    kct_display_controllers_configuration configuration = {0};
    configuration.controller = KCT_DISPLAY_CONTROLLERS_CONTROLLER_ST7796S;
    configuration.bus = KCT_DISPLAY_CONTROLLERS_BUS_HARDWARE_SPI;
    configuration.chip_select_gpio_number = 17;
    configuration.clock_gpio_number = 18;
    configuration.data_gpio_number = 19;
    configuration.data_command_gpio_number = 5;
    configuration.reset_gpio_number = GPIO_NUM_NC;
    configuration.panel_width_pixels = 32u;
    configuration.panel_height_pixels = 24u;
    configuration.qspi_clock_frequency_hertz = 12000000u;
    configuration.qspi_host = 2u;
    kct_display_controllers display = {0};
    kct_display_controllers_transfer transfer = {0};
    _Alignas(4) uint8_t pixels[8] = {0xF8u, 0u, 0u, 0x1Fu, 0u, 0u, 0u, 0u};
    assert(kct_display_controllers_initialize(&display, &configuration) == ESP_OK);
    if(!KCT_DISPLAY_NATIVE_ASYNC) {
        assert(kct_display_controllers_transfer_submit(&display, 0, 0, 1, 1, pixels, 8,
            &transfer) == ESP_ERR_NOT_SUPPORTED);
        assert(kct_display_controllers_deinitialize(&display) == ESP_OK);
        return;
    }
    const int commands = spi_four_pin_commands;
    assert(kct_display_controllers_transfer_submit(&display, 0, 0, 1, 1, pixels, 4,
        &transfer) == ESP_ERR_INVALID_SIZE);
    assert(kct_display_controllers_transfer_submit(&display, 0, 0, 1, 0, pixels + 1, 4,
        &transfer) == ESP_ERR_INVALID_ARG);
    incompatible_dma_buffer = pixels;
    assert(kct_display_controllers_transfer_submit(&display, 0, 0, 1, 1, pixels, 8,
        &transfer) == ESP_ERR_INVALID_ARG);
    incompatible_dma_buffer = NULL;
    assert(spi_four_pin_commands == commands);
    spi_queue_failure_on_call = spi_queue_calls + 1u;
    assert(kct_display_controllers_transfer_submit(&display, 0, 0, 1, 1, pixels, 8,
        &transfer) == ESP_FAIL);
    assert(display.async_transfer == NULL && !spi_acquired && !spi_cs_held);
    spi_queue_failure_on_call = 0u;
    const int before = spi_four_pin_pixel_bytes;
    assert(kct_display_controllers_transfer_submit(&display, 0, 0, 1, 1, pixels, 8,
        &transfer) == ESP_OK);
    assert(transfer.transaction.base.tx_buffer == pixels && spi_pending_count == 1u);
    assert(spi_four_pin_pixel_bytes == before);
    assert(kct_display_controllers_write_command(&display, 0x2Cu) == ESP_ERR_INVALID_STATE);
    assert(kct_display_controllers_deinitialize(&display) == ESP_ERR_INVALID_STATE);
    assert(kct_display_controllers_transfer_wait(&display, 0u) == ESP_ERR_TIMEOUT);
    bool pending = false;
    assert(kct_display_controllers_transfer_is_pending(&display, &pending) == ESP_OK && pending);
    assert(kct_display_controllers_transfer_cancel(&display, portMAX_DELAY) == ESP_OK);
    assert(spi_four_pin_pixel_bytes == before + 8);
    assert(memcmp(spi_four_pin_last_pixels, pixels, sizeof(pixels)) == 0);
    assert(kct_display_controllers_transfer_is_pending(&display, &pending) == ESP_OK && !pending);
    assert(kct_display_controllers_write_pixel(&display, 0, 0, 0xF800u) == ESP_OK);
    assert(kct_display_controllers_deinitialize(&display) == ESP_OK);
}

int main(void) {
    test_spi_native_async();
    test_qspi_native_async();
    test_duplicate_gpio();
    test_display_configuration_preflight();
    test_qspi();
    test_qspi_adaptive_memory();
    test_rgb_direct_memory();
    reset_mocks();
    kct_display_controllers_configuration alternate = sample_qspi();
    alternate.qspi_host = 2u;
    kct_display_controllers alternate_display = {0};
    assert(kct_display_controllers_initialize(&alternate_display,
        &alternate) == ESP_OK);
    assert(spi_selected_host == SPI3_HOST);
    assert(kct_display_controllers_deinitialize(&alternate_display) == ESP_OK);

    test_st7701s();
    test_st7701s_direct_fill();
    test_st7796s();
    test_four_pin_spi();
    test_st7262();
    test_co5300();
    test_mutex();
    test_motor_safety();
    test_cnc_safety();
    test_guarded_cnc_motion();
    test_tmc_reply();
    puts("PASS: ST7262 RGB565/16-bit SPI, CO5300 QSPI, ST7701S "
        "RGB565/9-bit SPI, ST7796S software/hardware SPI, NV3041A QSPI, "
        "GPIO, motor/CNC, TMC");
    return 0;
}

// End of file.
