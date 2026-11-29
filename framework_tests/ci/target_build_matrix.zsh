#!/bin/zsh
#
# File: framework_tests/ci/target_build_matrix.zsh
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
# Compile supported target/profile combinations independently to expose
# build-only integration errors. No board is flashed by this CI matrix.
#

# Build all test applications for the ESP32-S3 in Debug and Release modes.
# Run this script after activating the ESP-IDF development environment.

# Keep matrix entries isolated so cached output cannot mask a failure.
set -eu
set -o pipefail

# Define some colours for text output.
red_text='\033[0;31m'
yellow_text='\033[0;33m'
green_text='\033[32m'
end_colour_text='\033[0m'

# If script run with 'sh', inform to execute directly or invoke with 'zsh'.
if ! [ "${ZSH_VERSION:-}" ]
then
    printf "\n%b=== WARNING ===%b\n" "${yellow_text}" "${end_colour_text}"
    printf "\nPlease run %bzsh %s%b rather than %bsh %s%b.\n\n" \
        "${green_text}" "$0" "${end_colour_text}" \
        "${yellow_text}" "$0" "${end_colour_text}" >&2
    exit 1
fi

# Locate the framework relative to this script, regardless of where it is run.
cd -- "$(dirname -- "$0")/../.."
root_dir="$PWD"

# ESP-IDF must be activated before its idf.py build tool can be used.
if ! command -v idf.py >/dev/null 2>&1
then
    printf "%bERROR: ESP-IDF is not available.%b\n" \
        "${red_text}" "${end_colour_text}" >&2
    printf "Activate the ESP-IDF development environment first.\n" >&2
    exit 127
fi

# Use CCache when installed without overriding an explicit developer choice.
if [[ -z "${IDF_CCACHE_ENABLE:-}" ]] && command -v ccache >/dev/null 2>&1
then
    export IDF_CCACHE_ENABLE=1
fi

# Build each application in both modes, retaining separate build directories.
for example in \
    cnc_shield_test \
    motor_driver_test \
    motion_control_test \
    display_controller_test \
    touch_controller_test \
    microcontroller_detection_test \
    mcu_controller_board_test \
    sdcard_test usb_storage_test \
    display_touch_and_sdcard_controller_test; do

    for mode in debug release; do
        project="$root_dir/userland_test_applications/$example"
        build="$project/build/ci_$mode"

        # Supply the target directly. Calling set-target for every build
        # would clear the build tree and discard useful compiler output.
        # Use the supported Guition display and MCU controller board profile.
        idf.py -C "$project" -B "$build" \
            -DIDF_TARGET=esp32s3 \
            -DKCT_BUILD_TYPE="$mode" \
            -DKCT_DEVICE_CONFIGURATION_DEVICE=guition_jc4827w543c \
            -DKCT_MCU_CONTROLLER_BOARDS_DEVICE=guition_jc4827w543c \
            build

        # Report the memory usage of the compiled ESP-IDF components.
        idf.py -C "$project" -B "$build" size-components

    done

done

# End of file.
