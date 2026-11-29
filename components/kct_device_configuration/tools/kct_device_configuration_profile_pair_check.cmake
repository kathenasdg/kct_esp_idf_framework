#
# File: components/kct_device_configuration/tools/kct_device_configuration_profile_pair_check.cmake
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
#

# Check that an integrated display device is not paired with a different
# named microcontroller board at configuration time.
#
# The display YAML schema has a single boolean integrated_controller field.
# Read only the explicit value 1; full profile validation remains the
# responsibility of the host-side YAML generators.

file(STRINGS "${_kct_display_controller_boards_yaml}"
    _kct_integrated_controller_entries
    REGEX "^[ \t]*integrated_controller:[ \t]*1([ \t]*#.*)?[ \t]*$")

# A generic board declares no specific hardware identity. For a named board,
# an integrated display's device identity must match the board identity.
if(_kct_integrated_controller_entries AND
   NOT "${KCT_MCU_CONTROLLER_BOARDS_DEVICE}" STREQUAL "generic" AND
   NOT "${KCT_DEVICE_CONFIGURATION_DEVICE}" STREQUAL "${KCT_MCU_CONTROLLER_BOARDS_DEVICE}")
    message(FATAL_ERROR
        "Incompatible KCT device profiles: display '${KCT_DEVICE_CONFIGURATION_DEVICE}' "
        "contains an integrated microcontroller, but controller-board "
        "'${KCT_MCU_CONTROLLER_BOARDS_DEVICE}' identifies different hardware. "
        "Set KCT_MCU_CONTROLLER_BOARDS_DEVICE to '${KCT_DEVICE_CONFIGURATION_DEVICE}' "
        "for the matching board, or 'generic' when its identity is not declared. "
        "An earlier board setting can persist in the CMake cache.")
endif()

# End of file.
