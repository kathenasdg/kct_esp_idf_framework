#!/bin/zsh
#
# File: build_all_configurations.zsh
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
# Run the complete application/profile build matrix using isolated build
# directories. A failed command stops the matrix; existing targets are not
# deployed to hardware.
#

# Run all supported ESP-IDF device/board/example build combinations.

# Fail early: continuing after a failed build would hide a broken profile.
set -eu

red_text='\033[0;31m'
yellow_text='\033[0;33m'
green_text='\033[32m'
end_colour_text='\033[0m'

# Follow the invocation guard in clean_build_artifacts.zsh.
if ! [ "${ZSH_VERSION:-}" ]
then
    printf "\n%b=== WARNING ===%b\n" "${yellow_text}" "${end_colour_text}"
    printf "\nPlease run %bzsh %s%b rather than %bsh %s%b.\n\n" \
        "${green_text}" "$0" "${end_colour_text}" \
        "${yellow_text}" "$0" "${end_colour_text}"
    exit 1
fi

# Check we have 'idf.py' installed and available for use.
if ! [ -x "$(command -v idf.py)" ]
then
    printf "\n%b=== CRITICAL ===%b\n" "${red_text}" "${end_colour_text}"
    printf "\n'idf.py' could not be found.\n"
    printf "\nPlease check you have 'idf.py' installed on your system.\n"
    printf "\nUnable to continue, exiting program.\n\n"
    exit
fi

# Find the framework without relying on the caller's working directory.
cd -- "$(dirname -- "$0")/.."
root_dir="$PWD"

# If CCache is installed, let ESP-IDF reuse unchanged compiler output.
# Respect an explicit IDF_CCACHE_ENABLE=0 set by the developer.
if [[ -z "${IDF_CCACHE_ENABLE:-}" ]] && command -v ccache >/dev/null 2>&1
then
    export IDF_CCACHE_ENABLE=1
fi

# Keep a separate output directory for each application and build mode.
# Reuse it when selecting another display or MCU-board profile. The new
# profile values are passed to CMake on every build, so changed generated
# configuration is rebuilt, while unchanged ESP-IDF objects are retained.
# Developers may retain these directories across script runs by setting
# KCT_MATRIX_BUILD_ROOT to a directory of their choice.
if [[ -n "${KCT_MATRIX_BUILD_ROOT:-}" ]]
then
    build_root="$KCT_MATRIX_BUILD_ROOT"
    mkdir -p -- "$build_root"
else
    build_root=$(mktemp -d "${TMPDIR:-/tmp}/kct-idf-matrix.XXXXXXXX")
    trap 'rm -rf -- "$build_root"' EXIT HUP INT TERM
fi

# Set KCT_MATRIX_CLEAN_EACH=1 to rebuild each combination from scratch.
# This takes longer but is useful for checking clean-build isolation.
count=0
expected_builds=$((2 * 14 * 2))

# A named board must match an integrated display. Reuse one build tree
# only when both its application and its Debug/Release mode are unchanged.
for example in \
    cnc_shield_test \
    display_and_audio_controller_test \
    display_controller_test \
    display_touch_and_sdcard_controller_test \
    lvgl_colorworks \
    lvgl_gui_overkill \
    lvgl_stop_button_test \
    mcu_controller_board_test \
    microcontroller_detection_test \
    motion_control_test \
    motor_driver_test \
    sdcard_test \
    touch_controller_test \
    usb_storage_test; do
    for build_type in debug release; do
        project="$root_dir/userland_test_applications/$example"
        build="$build_root/${example}_${build_type}"

        for profile_pair in \
            guition_jc4827w543c:guition_jc4827w543c \
            generic:generic; do
            display_profile="${profile_pair%%:*}"
            board_profile="${profile_pair#*:}"
            count=$((count + 1))
            printf "%b[%d/%d]%b %s | display=%s | board=%s | mode=%s\n" \
                "${yellow_text}" "$count" "$expected_builds" "${end_colour_text}" \
                "$example" "$display_profile" "$board_profile" "$build_type"

            if [[ "${KCT_MATRIX_CLEAN_EACH:-0}" == "1" ]]
            then
                rm -rf -- "$build"
            fi

            # ESP-IDF only recompiles the inputs changed by this profile.
            idf.py \
                -C "$project" \
                -B "$build" \
                -DIDF_TARGET=esp32s3 \
                -DKCT_BUILD_TYPE="$build_type" \
                -DKCT_DEVICE_CONFIGURATION_DEVICE="$display_profile" \
                -DKCT_MCU_CONTROLLER_BOARDS_DEVICE="$board_profile" \
                build
        done
    done
done

esp_idf_version=$(idf.py --version)
printf "%bPASS: %d %s target builds completed.%b\n" \
    "${green_text}" "$count" "$esp_idf_version" "${end_colour_text}"

# End of file.
