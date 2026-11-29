#!/bin/zsh
#
# File: framework_tests/ci/hardware_smoke_test.zsh
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
# Build four hardware smoke-test examples; flash only the diagnostic example
# when explicitly requested. This cannot replace host unit regressions.
#

# Build selected hardware test applications. Flash only with an explicit flag.
# A hardware smoke check must stop if setup, flash or monitoring fails.
set -eu

red_text='\033[0;31m'
yellow_text='\033[0;33m'
green_text='\033[32m'
end_colour_text='\033[0m'

if ! [ "${ZSH_VERSION:-}" ]
then
    printf "\n%b=== WARNING ===%b\n" \
        "${yellow_text}" "${end_colour_text}"
    printf "Run this script using zsh, not sh or bash.\n" >&2
    exit 1
fi

cd -- "$(dirname -- "$0")/../.."
root_dir="$PWD"

if ! command -v idf.py >/dev/null 2>&1
then
    printf "%bESP-IDF is not configured.%b\n" \
        "${red_text}" "${end_colour_text}" >&2
    exit 127
fi

for application in microcontroller_detection_test \
    display_touch_and_sdcard_controller_test cnc_shield_test usb_storage_test
do
    project="$root_dir/userland_test_applications/$application"
    printf "%bBuilding %s%b\n" \
        "${yellow_text}" "$application" "${end_colour_text}"
    (cd -- "$project" && idf.py build)
done

# Never write to connected hardware without an explicit developer choice.
if [ "${KCT_FLASH_TESTS:-0}" = "1" ]
then
    printf "%bFlashing the diagnostic test only.%b\n" \
        "${green_text}" "${end_colour_text}"
    (cd -- "$root_dir/userland_test_applications/microcontroller_detection_test" && idf.py flash)
fi

printf "%bHardware test builds complete.%b\n" \
    "${green_text}" "${end_colour_text}"

# End of file.
