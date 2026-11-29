///
/// @file kct_device_configuration.c
///
/// @brief Returns build-time selected display and MCU-board profiles.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <string.h>

#include "kct_device_configuration_display_controller_boards_build_config.h"
#include "kct_device_configuration_mcu_controller_boards.h"
#include "kct_device_configuration.h"

/// @brief The generated objects have static lifetime, so no allocations are
/// needed.
/// @details The display and board selectors are independent CMake choices.
/// Each points at its own generated, statically allocated configuration object.
static const kct_device_configuration_active_profiles selected_profiles = {
    .display = &kct_device_configuration_display_controller_boards_build_config,
    .mcu_board = &kct_device_configuration_mcu_controller_boards_build_config
};

/// @brief Return the static pair of generated profiles.
/// @details No copying, memory allocation or hardware interrogation occurs;
/// both pointers refer to constant build products.
/// @return The same static profile pair on every call.
const kct_device_configuration_active_profiles
    *kct_device_configuration_get_profiles(void)
{
    return &selected_profiles;
}

/// @brief Build the common identity view for the display profile.
/// @details Copy only the pointers to generated string literals, keeping the
/// original display configuration unchanged.
/// @return An identity value with borrowed strings.
kct_device_configuration_identity
    kct_device_configuration_get_display_identity(void)
{
    // The common identity is a view: these pointers still belong to the
    // profile.
    const kct_device_configuration_profile *profile = selected_profiles.display;

    return (kct_device_configuration_identity){
        .device_id = profile->device_id,
        .device_name = profile->device_name,
        .manufacturer = profile->manufacturer,
        .model_name = profile->model_name,
        .hardware_revision = profile->hardware_revision,
        .microcontroller_chip = profile->microcontroller_chip,
        .microcontroller_module = profile->microcontroller_module
    };
}

/// @brief Build the common identity view for the MCU-board profile.
/// @details The MCU-board field named device_model is presented as model_name
/// to match the shared identity interface.
/// @return An identity value with borrowed strings.
kct_device_configuration_identity
    kct_device_configuration_get_mcu_board_identity(void)
{
    // Unlike the display profile, the MCU-board type calls its model
    // device_model.
    const kct_device_configuration_mcu_controller_boards_build_configuration
        *profile =
        selected_profiles.mcu_board;

    return (kct_device_configuration_identity){
        .device_id = profile->device_id,
        .device_name = profile->device_name,
        .manufacturer = profile->manufacturer,
        .model_name = profile->device_model,
        .hardware_revision = profile->hardware_revision,
        .microcontroller_chip = profile->microcontroller_chip,
        .microcontroller_module = profile->microcontroller_module
    };
}

/// @brief Return the selected display profile object.
/// @details The generator defines the object during the build; this accessor
/// simply exposes its stable address.
/// @return An immutable pointer to the display profile.
const kct_device_configuration_profile *
kct_device_configuration_get_display_controller_boards_build_profile(void)
{
    return &kct_device_configuration_display_controller_boards_build_config;
}

/// @brief Return the selected MCU-board profile object.
/// @details Board is selected through CMake and injected into the firmware.
/// @return An immutable pointer to the MCU-board profile.
const kct_device_configuration_mcu_controller_boards_build_configuration *
kct_device_configuration_get_mcu_controller_boards_build_profile(void)
{
    return &kct_device_configuration_mcu_controller_boards_build_config;
}

/// @brief Compare configured and detected microcontroller model names.
/// @details The special configured string any accepts any non-empty detected
/// model; a NULL or empty detected name is never accepted.
/// @param configured_chip Requested chip name or any.
/// @param detected_chip Chip name obtained from the running platform.
/// @return true for a compatible, non-empty detected model.
bool kct_device_configuration_chip_is_compatible(
    const char *configured_chip, const char *detected_chip)
{
    if(configured_chip == NULL || detected_chip == NULL || detected_chip[0] ==
        '\0') {
        return false;
    }

    return strcmp(configured_chip, "any") == 0 ||
        strcmp(configured_chip, detected_chip) == 0;
}

// End of file.
