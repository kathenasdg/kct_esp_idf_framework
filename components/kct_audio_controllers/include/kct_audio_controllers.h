///
/// @file kct_audio_controllers.h
///
/// @brief Typed standard-I2S playback and capture for KCT display boards.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "freertos/FreeRTOS.h"

#include "driver/i2s_std.h"
#include "esp_err.h"

#include "kct_device_configuration_display_controllers.h"

/// @brief An audio controller and the I2S channels it currently owns.
/// @details Initialise this structure to zero before its first use. I2S
/// channels and an optional amplifier-enable GPIO belong to this component;
/// the display and touch drivers remain independent. Calls on one object
/// must be serialised by the application; the object is not thread-safe.
typedef struct {
    /// @brief Output channel, or NULL if no output was configured.
    i2s_chan_handle_t transmit_channel;
    /// @brief Input channel, or NULL if no input was configured.
    i2s_chan_handle_t receive_channel;
    /// @brief Configuration copied from the immutable selected device profile.
    kct_device_configuration_audio_configuration configuration;
    /// @brief True after both required channels have started successfully.
    bool initialized;
    /// @brief Track enabled channels to permit partial-failure cleanup.
    bool transmit_enabled;
    bool receive_enabled;
    /// @brief True if this component set up the amplifier-enable pin.
    bool amplifier_gpio_owned;
} kct_audio_controllers;

/// @brief Start standard (Philips) I2S PCM using explicitly supplied wiring.
/// @details A profile must declare input and/or output, a sample rate, sample
/// width, channel count and non-overlapping pins. 16- and 32-bit signed PCM
/// is supported, with mono or interleaved stereo samples. Audio samples are
/// passed without resampling, decoding, mixing or volume adjustment. This
/// component is an I2S master, not a slave; external codecs must accept the
/// standard I2S protocol. If a codec requires I2C register programming,
/// callers must set that up separately before attempting playback. A mono
/// amplifier fed from a stereo bus may select only one side; duplicate mono
/// samples into both channels where the board needs it.
/// @param controller Caller-owned, zero-initialised controller object.
/// @param configuration I2S wiring and sample format to copy into controller.
/// @return ESP_OK on success or an ESP-IDF error. A failed initialisation
/// automatically releases the channels and GPIO acquired by this call.
esp_err_t kct_audio_controllers_initialize(
    kct_audio_controllers *controller,
    const kct_device_configuration_audio_configuration *configuration);

/// @brief Start audio using the selected display-board YAML audio section.
/// @details Performs the active display/touch/audio GPIO conflict check before
/// allocating channels; SD and USB GPIOs are optional and are not activated.
/// Boards with no declared I2S wiring return ESP_ERR_NOT_SUPPORTED.
/// @param controller Caller-owned, zero-initialised object.
esp_err_t kct_audio_controllers_initialize_from_build_profile(
    kct_audio_controllers *controller);

/// @brief Write complete signed PCM frames to the configured output.
/// @details Buffer bytes must contain complete mono or interleaved stereo
/// frames in the configured 16- or 32-bit native little-endian sample width.
/// A timeout may return fewer bytes than requested; inspect bytes_written.
/// A timeout_milliseconds of UINT32_MAX means wait indefinitely.
/// @param controller A running controller with output enabled.
/// @param pcm_bytes Caller-owned PCM buffer; retained only during this call.
/// @param size_bytes Size in bytes, divisible by the audio frame size.
/// @param bytes_written Receives transferred byte count, including on errors.
/// @param timeout_milliseconds Maximum wait in milliseconds (UINT32_MAX for
/// indefinite).
esp_err_t kct_audio_controllers_write(
    kct_audio_controllers *controller, const uint8_t *pcm_bytes,
    size_t size_bytes, size_t *bytes_written, uint32_t timeout_milliseconds);

/// @brief Read complete signed PCM frames from a configured I2S microphone.
/// @details The device profile must explicitly enable input. This is raw PCM;
/// ADC/microphone formats other than standard I2S require another driver.
/// Read byte counts may be shorter than requested after a timeout.
/// @param controller A running controller with input enabled.
/// @param pcm_bytes Writable, caller-owned destination for captured PCM.
/// @param size_bytes Capacity in bytes, divisible by the audio frame size.
/// @param bytes_read Receives transferred byte count, including on errors.
/// @param timeout_milliseconds Maximum wait in milliseconds (UINT32_MAX for
/// indefinite).
esp_err_t kct_audio_controllers_read(
    kct_audio_controllers *controller, uint8_t *pcm_bytes,
    size_t size_bytes, size_t *bytes_read, uint32_t timeout_milliseconds);

/// @brief Stop both channels and release all resources held by the controller.
/// @details Safe for a zero-initialised or already deinitialised object.
/// Amplifier-enable is driven inactive before its GPIO is released; it is
/// never forced on during error cleanup. The first cleanup error is returned.
esp_err_t kct_audio_controllers_deinitialize(
    kct_audio_controllers *controller);

// End of file.
