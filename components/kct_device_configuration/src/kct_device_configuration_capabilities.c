///
/// @file kct_device_configuration_capabilities.c
///
/// @brief Central display and touch capability information, shared with YAML
/// tools.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <stddef.h>
#include <string.h>

#include "kct_device_configuration_capabilities.h"

/// @note YAML profile capability is narrower than driver capability. RGB panels
/// require additional timing and GPIO information absent from the current YAML
/// schema.
/// @details Each entry lists three progressively narrower interface sets:
/// what the driver implements, what the YAML schema can describe and what
/// can be initialised without additional panel-specific information.
static const kct_device_configuration_display_capability display_capabilities[]
    = {
    {"NV3041A", KCT_DEVICE_CONFIGURATION_INTERFACE_SPI |
        KCT_DEVICE_CONFIGURATION_INTERFACE_QSPI,
     KCT_DEVICE_CONFIGURATION_INTERFACE_SPI |
         KCT_DEVICE_CONFIGURATION_INTERFACE_QSPI,
     KCT_DEVICE_CONFIGURATION_INTERFACE_QSPI},
    {"ILI6485", KCT_DEVICE_CONFIGURATION_INTERFACE_SPI,
     KCT_DEVICE_CONFIGURATION_INTERFACE_SPI, 0u},
    {"ST7701S", KCT_DEVICE_CONFIGURATION_INTERFACE_RGB, 0u, 0u},
    {"ST7796S", KCT_DEVICE_CONFIGURATION_INTERFACE_SPI,
     KCT_DEVICE_CONFIGURATION_INTERFACE_SPI,
         KCT_DEVICE_CONFIGURATION_INTERFACE_SPI},
    {"ST7262", KCT_DEVICE_CONFIGURATION_INTERFACE_RGB, 0u, 0u},
    {"CO5300", KCT_DEVICE_CONFIGURATION_INTERFACE_QSPI,
     KCT_DEVICE_CONFIGURATION_INTERFACE_QSPI, 0u}
};

/// @details Touch addresses use seven-bit notation. A negative fixed address
/// means the controller has no single prescribed address in this table.
static const kct_device_configuration_touch_capability touch_capabilities[] = {
    {"GT911", "gt911", -1},
    {"FT6336U", "ft6336u", 0x38},
    {"CST816S", "cst816s", 0x15},
    {"CST9220", "cst9220", 0x5A},
    {"GENERIC", "generic", -1}
};

/// @brief Search the internal display capability table by name.
/// @details Only exact names published in the table can pass; the returned
/// entry is never allocated or copied.
/// @param controller_name Case-sensitive controller label.
/// @return A capability entry or NULL.
const kct_device_configuration_display_capability *
kct_device_configuration_find_display_capability(const char *controller_name)
{
    if(controller_name == NULL) {
        return NULL;
    }

    for(size_t index = 0u; index < sizeof(display_capabilities) /
        sizeof(display_capabilities[0]); index++) {
        if(strcmp(controller_name, display_capabilities[index].controller_name)
            == 0) {
            return &display_capabilities[index];
        }
    }

    return NULL;
}

/// @brief Map a textual bus interface onto its flag value.
/// @details Unknown names have no flag so callers can reject an unsupported
/// configuration with a simple bit-mask test.
/// @param interface_name SPI, SPI4, QSPI or RGB.
/// @return The corresponding interface flag, or zero.
unsigned int kct_device_configuration_interface_bit(const char *interface_name)
{
    if(interface_name == NULL) {
        return 0u;
    }

    if(strcmp(interface_name, "SPI") == 0 ||
        strcmp(interface_name, "SPI4") == 0) {
        return KCT_DEVICE_CONFIGURATION_INTERFACE_SPI;
    }

    if(strcmp(interface_name, "QSPI") == 0) {
        return KCT_DEVICE_CONFIGURATION_INTERFACE_QSPI;
    }

    if(strcmp(interface_name, "RGB") == 0) {
        return KCT_DEVICE_CONFIGURATION_INTERFACE_RGB;
    }

    return 0u;
}

/// @brief Check advertised driver support for the requested bus.
/// @details Driver support is independent of the narrower YAML schema and panel
/// readiness capability sets.
/// @param controller_name Display controller.
/// @param interface_name Requested interface.
/// @return true if the driver capability mask includes the requested bus.
bool kct_device_configuration_display_supports_interface(
    const char *controller_name, const char *interface_name)
{
    const kct_device_configuration_display_capability *capability =
        kct_device_configuration_find_display_capability(controller_name);

    const unsigned int interface_bit =
        kct_device_configuration_interface_bit(interface_name);

    // Only ST7796S has the four-pin hardware SPI display driver.
    if(interface_name != NULL && strcmp(interface_name, "SPI4") == 0 &&
        (controller_name == NULL ||
         strcmp(controller_name, "ST7796S") != 0)) {
        return false;
    }

    return capability != NULL && interface_bit != 0u &&
        (capability->driver_interfaces & interface_bit) != 0u;
}

/// @brief Check YAML schema coverage for a particular display bus.
/// @details Some controllers support more at the driver level than the current
/// schema can describe.
/// @param controller_name Display controller.
/// @param interface_name Requested interface.
/// @return true if the schema capability mask includes the bus.
bool kct_device_configuration_display_yaml_supports_interface(
    const char *controller_name, const char *interface_name)
{
    const kct_device_configuration_display_capability *capability =
        kct_device_configuration_find_display_capability(controller_name);

    const unsigned int interface_bit =
        kct_device_configuration_interface_bit(interface_name);

    // Only ST7796S has the four-pin hardware SPI display driver.
    if(interface_name != NULL && strcmp(interface_name, "SPI4") == 0 &&
        (controller_name == NULL ||
         strcmp(controller_name, "ST7796S") != 0)) {
        return false;
    }

    return capability != NULL && interface_bit != 0u &&
           (capability->yaml_profile_interfaces & interface_bit) != 0u;
}

/// @brief Check the minimum configuration needed for start-up.
/// @details Only controller and bus combinations flagged as needing no further
/// panel-specific data are ready.
/// @param controller_name Display controller.
/// @param interface_name Requested interface.
/// @return true when the ready-profile capability mask includes the bus.
bool kct_device_configuration_display_profile_is_ready(
    const char *controller_name, const char *interface_name)
{
    const kct_device_configuration_display_capability *capability =
        kct_device_configuration_find_display_capability(controller_name);

    const unsigned int interface_bit =
        kct_device_configuration_interface_bit(interface_name);

    // Only ST7796S has the four-pin hardware SPI display driver.
    if(interface_name != NULL && strcmp(interface_name, "SPI4") == 0 &&
        (controller_name == NULL ||
         strcmp(controller_name, "ST7796S") != 0)) {
        return false;
    }

    return capability != NULL && interface_bit != 0u &&
        (capability->ready_profile_interfaces & interface_bit) != 0u;
}

/// @brief Search for touch-controller selection and address rules.
/// @details Controller names in this lookup are case-sensitive and reference a
/// fixed, immutable table.
/// @param controller_name Name of the controller.
/// @return A touch capability entry or NULL.
const kct_device_configuration_touch_capability *
kct_device_configuration_find_touch_capability(const char *controller_name)
{
    if(controller_name == NULL) {
        return NULL;
    }

    for(size_t index = 0u; index < sizeof(touch_capabilities) /
        sizeof(touch_capabilities[0]); index++) {
        if(strcmp(controller_name, touch_capabilities[index].controller_name)
            == 0) {
            return &touch_capabilities[index];
        }
    }

    return NULL;
}

/// @brief Validate a touch I2C address against controller metadata.
/// @details Reject addresses outside the seven-bit range. GT911 accepts two
/// reset-selectable addresses; controllers with fixed addresses require the
/// configured value.
/// @param controller_name Touch controller name.
/// @param address Seven-bit numeric address.
/// @return true if the address is allowed.
bool kct_device_configuration_touch_address_is_valid(
    const char *controller_name, int address)
{
    const kct_device_configuration_touch_capability *capability =
        kct_device_configuration_find_touch_capability(controller_name);

    if(capability == NULL || address < 0 || address > 127) {
        return false;
    }

    // GT911 reads its address selection from the reset/interrupt wiring.
    if(strcmp(controller_name, "GT911") == 0) {
        return address == 0x5D || address == 0x14;
    }

    return capability->fixed_i2c_address < 0 || capability->fixed_i2c_address
        == address;
}

/// @brief Match a YAML touch selection to a driver controller name.
/// @details Automatic selection is deliberately limited to the two touch
/// controllers currently probed; other selections use the canonical names
/// stored in the table.
/// @param selection_name Configured YAML selection.
/// @param controller_name Exact controller name.
/// @return true for a supported pairing.
bool kct_device_configuration_touch_selection_matches(
    const char *selection_name, const char *controller_name)
{
    if(selection_name == NULL || controller_name == NULL) {
        return false;
    }

    const kct_device_configuration_touch_capability *capability =
        kct_device_configuration_find_touch_capability(controller_name);

    if(capability == NULL) {
        return false;
    }

    if(strcmp(selection_name, "automatic") == 0) {
        // Automatic detection currently probes GT911 and FT6336U only.
        return strcmp(controller_name, "GT911") == 0 ||
               strcmp(controller_name, "FT6336U") == 0;
    }

    return strcmp(selection_name, capability->selection_name) == 0;
}

// End of file.
