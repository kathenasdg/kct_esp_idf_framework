///
/// @file kct_device_configuration.h
///
/// @brief Typed access and validation for the two active hardware profiles.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once

#include "kct_device_configuration_display_controllers.h"
#include "kct_device_configuration_mcu_controller_boards.h"
#include "kct_device_configuration_capabilities.h"

/// @brief Common identity view without changing the existing generated
/// structures.
/// @note String fields are owned by the generated, immutable build profiles.
typedef struct {
    /// @brief Stable YAML identifier, such as generic or guition_jc4827w543c.
    const char *device_id;
    const char *device_name; ///< Human-readable device name for diagnostics.
    /// @brief Optional manufacturer name, or an empty string.
    const char *manufacturer;
    /// @brief Printed model name, normalised across display and MCU profiles.
    const char *model_name;
    /// @brief Revision recorded in the profile, if known.
    const char *hardware_revision;
    /// @brief Configured chip model, or any for a generic profile.
    const char *microcontroller_chip;
    /// @brief Module identification if the board YAML supplies one.
    const char *microcontroller_module;
} kct_device_configuration_identity;

/// @brief Two independently selected build-time profiles, with their original
/// types.
typedef struct {
    /// @brief Display/touch configuration selected by the build.
    const kct_device_configuration_profile *display;
    /// @brief Separate microcontroller-board configuration selected by the
    /// build.
    const kct_device_configuration_mcu_controller_boards_build_configuration
        *mcu_board;
} kct_device_configuration_active_profiles;

/// @brief A single set of outcomes for profile readiness and compatibility.
/// @details Results report the first rejected part of the build-time profile,
/// not a live hardware probe or an attempt to configure pins.
typedef enum {
    /// @brief Profile passed the checks performed by this validator.
    KCT_DEVICE_CONFIGURATION_VALID = 0,
    /// @brief Required profile data or wiring has not been supplied.
    KCT_DEVICE_CONFIGURATION_INCOMPLETE,
    /// @brief Named controller or touch selection is not supported.
    KCT_DEVICE_CONFIGURATION_UNSUPPORTED_CONTROLLER,
    /// @brief Configured interface is unavailable for this controller.
    KCT_DEVICE_CONFIGURATION_UNSUPPORTED_INTERFACE,
    /// @brief A required GPIO is missing or outside an allowed range.
    KCT_DEVICE_CONFIGURATION_INVALID_GPIO,
    /// @brief Two connections claim the same disallowed GPIO assignment.
    KCT_DEVICE_CONFIGURATION_CONFLICTING_GPIO,
    /// @brief Selected profiles or detected chip names do not match.
    KCT_DEVICE_CONFIGURATION_INCOMPATIBLE_CHIP,
    /// @brief The chosen display and MCU-board identities contradict one
    /// another.
    KCT_DEVICE_CONFIGURATION_PROFILE_CONFLICT,
    /// @brief A required profile pointer was not supplied.
    KCT_DEVICE_CONFIGURATION_INVALID_ARGUMENT
} kct_device_configuration_validation_status;

/// @brief Return the two profiles compiled into this firmware.
/// @details The returned pointer refers to a static pair of generated
/// configuration objects. Neither this function nor the profiles perform
/// hardware discovery.
/// @return A non-NULL pointer which remains valid for the lifetime of the
/// firmware.
const kct_device_configuration_active_profiles
    *kct_device_configuration_get_profiles(void);

/// @brief Get the identity fields of the selected display device.
/// @details Create a small value containing borrowed string pointers from the
/// generated display profile. Only identity data is exposed; bus and pin
/// details remain in the full profile.
/// @return An identity value whose strings must not be modified or freed.
kct_device_configuration_identity
    kct_device_configuration_get_display_identity(void);

/// @brief Get the identity fields of the selected microcontroller board.
/// @details Normalise the MCU-board device_model field into the shared
/// model_name field for callers displaying either type of device.
/// @return An identity value containing borrowed, immutable strings.
kct_device_configuration_identity
    kct_device_configuration_get_mcu_board_identity(void);

/// @brief Provide readable text for a profile validation result.
/// @details Messages are static descriptions of validation status, not
/// diagnostics collected from physical hardware.
/// @param status The result returned by one of the validation functions.
/// @return An immutable message string, including a fallback for an unknown
/// status.
const char *kct_device_configuration_validation_message(
    kct_device_configuration_validation_status status);

/// @brief Check the selected display and optional touch configuration.
/// @details Check required values, controller capabilities, chip compatibility
/// and the GPIO assignments used by the configured buses. Validation is based
/// on profile data, not on probing the display.
/// @param profile Display profile to check.
/// @param detected_chip Detected chip model, or NULL to skip that comparison.
/// @return A status explaining the first detected problem, or VALID.
kct_device_configuration_validation_status
    kct_device_configuration_validate_display_profile(
    const kct_device_configuration_profile *profile, const char *detected_chip);

/// @brief Validate optional I2S audio wiring before driver allocation.
/// @details A disabled profile is deliberately INCOMPLETE; it does not
/// authorise an I2S peripheral. This validates pin ranges and duplicate
/// assignments, but cannot establish that an external codec is connected.
kct_device_configuration_validation_status
    kct_device_configuration_validate_audio_profile(
        const kct_device_configuration_audio_configuration *audio,
        const char *configured_chip);

/// @brief Check the selected MCU-board identity and GPIO ranges.
/// @details Named boards must agree with their device identifiers. An
/// intentionally generic board always remains INCOMPLETE because it is not
/// a verified hardware pinout.
/// @param profile MCU-board profile to check.
/// @param detected_chip Detected chip model, or NULL to skip that comparison.
/// @return A status explaining the first detected problem, or VALID.
kct_device_configuration_validation_status
    kct_device_configuration_validate_mcu_board_profile(
    const kct_device_configuration_mcu_controller_boards_build_configuration
        *profile,
    const char *detected_chip);

/// @brief Check both profiles and their documented shared-hardware limits.
/// @details Compare integrated-board identity, chip requirements and the two
/// individual profiles, then reject display pins that reuse fixed-function
/// board connections.
/// @param profiles Pair of profiles to validate.
/// @param detected_chip Detected chip model, or NULL to skip physical-chip
/// comparison.
/// @return The first configuration problem found, or VALID.
/// @note Does not discover the board, reserve GPIOs or test wiring
/// electrically.
kct_device_configuration_validation_status
    kct_device_configuration_validate_profiles(
    const kct_device_configuration_active_profiles *profiles,
        const char *detected_chip);

/// @brief A GPIO use which can be checked without changing hardware.
typedef enum {
    KCT_DEVICE_CONFIGURATION_PIN_EXCLUSIVE = 0,
    KCT_DEVICE_CONFIGURATION_PIN_I2C_DATA,
    KCT_DEVICE_CONFIGURATION_PIN_I2C_CLOCK
} kct_device_configuration_pin_role;

/// @brief A pin and its readable owner name, without allocated memory.
typedef struct {
    gpio_num_t gpio;
    kct_device_configuration_pin_role role;
    const char *owner;
} kct_device_configuration_pin_claim;

/// @brief The first conflicting pair found in the requested hardware.
typedef struct {
    gpio_num_t gpio;
    const char *first_owner;
    const char *second_owner;
} kct_device_configuration_pin_conflict;

/// @brief Check a set of pin claims before connecting hardware.
/// @details Matching I2C data or clock signals may share a bus. Other
/// repeated pin numbers are rejected. A negative GPIO means not connected.
/// @param claims Caller-owned list of pins and their uses.
/// @param count Number of entries in the list.
/// @param conflict Optional output with the first conflicting pair.
/// @return VALID or a clear validation error.
kct_device_configuration_validation_status
    kct_device_configuration_check_gpio_claims(
        const kct_device_configuration_pin_claim *claims, size_t count,
        kct_device_configuration_pin_conflict *conflict);

/// @brief Check only the peripherals the application intends to start.
/// @details Display and enabled touch are always checked. Optional SD, USB
/// and I2S audio are checked when requested. The function checks declared
/// wiring only; it does not configure pins or probe connected hardware.
/// @param profiles Pair of build-selected display and MCU board profiles.
/// @param use_sdcard Include the board's SD-card connections when true.
/// @param use_usb Include USB data connections when true.
/// @param use_audio Include active audio connections when true.
/// @param conflict Optional output identifying the first pin conflict.
/// @return VALID, or the first rejected peripheral or pin assignment.
kct_device_configuration_validation_status
    kct_device_configuration_check_active_peripherals(
        const kct_device_configuration_active_profiles *profiles,
        bool use_sdcard, bool use_usb, bool use_audio,
        kct_device_configuration_pin_conflict *conflict);

// End of file.
