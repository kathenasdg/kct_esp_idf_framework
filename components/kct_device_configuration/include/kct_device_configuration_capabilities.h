///
/// @file kct_device_configuration_capabilities.h
///
/// @brief Shared controller capabilities for build-time profiles and firmware.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once

#include <stdbool.h>
#include <stdint.h>

/// @brief Interface flags used by the three capability masks.
/// @details These are individual bit values, not sequential interface IDs.
enum {
    KCT_DEVICE_CONFIGURATION_INTERFACE_SPI = 1u,
    KCT_DEVICE_CONFIGURATION_INTERFACE_QSPI = 2u,
    KCT_DEVICE_CONFIGURATION_INTERFACE_RGB = 4u
};

/// @brief Capabilities describe a controller driver, not a complete device
/// board.
typedef struct {
    /// @brief Case-sensitive controller name used for lookups.
    const char *controller_name;
    /// @brief Bit mask of bus modes the driver can handle.
    unsigned int driver_interfaces;
    /// @brief Bus pins supported by the YAML schema.
    unsigned int yaml_profile_interfaces;
    /// @brief No further panel-specific start-up data needed.
    unsigned int ready_profile_interfaces;
} kct_device_configuration_display_capability;

/// @brief Touch controller metadata used to validate the selected I2C
/// connection.
typedef struct {
    /// @brief Case-sensitive controller name used for lookups.
    const char *controller_name;
    /// @brief Lower-case YAML selection string for this controller.
    const char *selection_name;
    int8_t fixed_i2c_address; ///< Seven-bit I2C address; -1 when not fixed.
} kct_device_configuration_touch_capability;

/// @brief Find the registered capabilities of a display controller.
/// @details Look up a controller by its exact, case-sensitive name in the
/// built-in capability table.
/// @param controller_name Display controller name from a profile.
/// @return A borrowed, immutable table entry, or NULL if not recognised.
const kct_device_configuration_display_capability *
kct_device_configuration_find_display_capability(const char *controller_name);

/// @brief Convert a display interface name to a capability flag.
/// @details SPI, QSPI and RGB are represented by distinct bits for use in
/// capability masks.
/// @param interface_name Case-sensitive interface label.
/// @return The matching interface bit, or zero for an unknown or absent name.
unsigned int kct_device_configuration_interface_bit(const char *interface_name);

/// @brief Check driver-level display interface support.
/// @details Driver support alone does not mean that the current YAML schema
/// describes all the pins or that a panel can be started without extra
/// configuration.
/// @param controller_name Display controller name.
/// @param interface_name Requested bus name.
/// @return true if the registered driver supports the requested interface.
bool kct_device_configuration_display_supports_interface(
    const char *controller_name, const char *interface_name);

/// @brief Check whether a display bus can be described in YAML.
/// @details The profile schema intentionally supports fewer interface variants
/// than some drivers; for example, RGB timing and pin assignments are not
/// currently represented.
/// @param controller_name Display controller name.
/// @param interface_name Requested bus name.
/// @return true if that controller and bus can be configured by the YAML
/// schema.
bool kct_device_configuration_display_yaml_supports_interface(
    const char *controller_name, const char *interface_name);

/// @brief Check profile-based panel initialisation readiness.
/// @details This stricter capability flag identifies combinations that do not
/// require additional panel-specific initialisation data beyond the existing
/// profile.
/// @param controller_name Display controller name.
/// @param interface_name Requested bus name.
/// @return true if the configuration is marked ready for profile-based
/// start-up.
bool kct_device_configuration_display_profile_is_ready(
    const char *controller_name, const char *interface_name);

/// @brief Find built-in information about a touch controller.
/// @details The entry contains the expected selection label and an optional
/// fixed seven-bit I2C address.
/// @param controller_name Exact, case-sensitive controller name.
/// @return A borrowed immutable entry, or NULL if not recognised.
const kct_device_configuration_touch_capability *
kct_device_configuration_find_touch_capability(const char *controller_name);

/// @brief Check the configured seven-bit I2C address for a touch controller.
/// @details GT911 may use either of its two reset-selected addresses; other
/// entries use their recorded fixed address or allow any valid seven-bit
/// address.
/// @param controller_name Name of a registered touch controller.
/// @param address Configured seven-bit bus address.
/// @return true if the address is permitted for that controller.
bool kct_device_configuration_touch_address_is_valid(
    const char *controller_name, int address);

/// @brief Check a touch selection label against a controller.
/// @details The automatic selection currently matches only the GT911 and
/// FT6336U probes. Other selections must match the controller metadata exactly.
/// @param selection_name YAML selection name such as gt911 or automatic.
/// @param controller_name Controller name such as GT911.
/// @return true if this selection can identify the named controller.
bool kct_device_configuration_touch_selection_matches(
    const char *selection_name, const char *controller_name);

// End of file.
