#!/bin/zsh
#
# File: framework_tests/component_memory_usage.zsh
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
# Build the chosen example before reporting linked component sizes. These static
# measurements cannot predict runtime heap pressure or allocations.
#

# Determine approximate static memory usage of ESP-IDF components.
#
# Usage:
#
#   zsh framework_tests/component_memory_usage.zsh
#
#   zsh framework_tests/component_memory_usage.zsh touch_controller_test
#
#   zsh framework_tests/component_memory_usage.zsh display_touch_and_sdcard_controller_test build/release
#
#   zsh framework_tests/component_memory_usage.zsh display_touch_and_sdcard_controller_test build esp32s3
#
# An existing project's target and build mode are retained. For a new project,
# ESP32-S3 is selected by default; the third argument overrides the target.

# Missing build data is an error, never a zero-byte measurement.
set -eu
set -o pipefail

# Locate the framework and selected ESP-IDF example.

framework_dir="${0:A:h:h}"

example_name="${1:-display_touch_and_sdcard_controller_test}"
build_dir="${2:-build}"
target="${3:-}"

project_dir="${framework_dir}/userland_test_applications/${example_name}"

# Check that the selected project exists.

if [[ ! -f "${project_dir}/CMakeLists.txt" ]]; then
    printf "ERROR: Unknown example: %s\n" "${example_name}" >&2
    exit 1
fi

# Resolve the build directory against the selected example, not the shell's
# original working directory. ESP-IDF will otherwise use an unrelated cache.

if [[ "${build_dir}" != /* ]]; then
    build_dir="${project_dir}/${build_dir}"
fi

# Respect the target saved in an existing sdkconfig. For a new test project,
# choose ESP32-S3 explicitly rather than ESP-IDF's implicit ESP32 default.
# In particular, the ESP32 target has no RGB LCD peripheral headers.

if [[ -z "${target}" && -z "${IDF_TARGET:-}" ]]; then
    if [[ ! -f "${project_dir}/sdkconfig" &&
          ! -f "${project_dir}/sdkconfig.release" ]]; then
        target="esp32s3"
    fi
fi

idf_arguments=(-B "${build_dir}")

if [[ -n "${target}" ]]; then
    idf_arguments+=("-DIDF_TARGET=${target}")
fi

# Check that ESP-IDF has been activated.

if ! command -v idf.py >/dev/null 2>&1; then
    printf "ERROR: ESP-IDF is not available.\n" >&2
    printf "Activate the ESP-IDF environment first.\n" >&2
    exit 1
fi

# Create a timestamped directory to retain measurements.

timestamp="$(date '+%Y%m%d_%H%M%S')"

report_dir="${framework_dir}/memory_reports/${example_name}/${timestamp}"

mkdir -p "${report_dir}"

build_log="${report_dir}/build.log"
summary_report="${report_dir}/summary.txt"
components_report="${report_dir}/components.txt"
files_report="${report_dir}/files.txt"

printf "\nKCT ESP-IDF Component Memory Analysis\n"
printf "=====================================\n\n"

printf "Example:     %s\n" "${example_name}"
printf "Build:       %s\n" "${build_dir}"
printf "Target:      %s\n" "${target:-existing project setting}"
printf "Reports:     %s\n\n" "${report_dir}"

# Rebuilding ensures the reported static sizes match the current sources.
# Build the firmware to ensure that the linker map is current.
#
# Existing CMake configuration and profile selections are retained.

printf "Building firmware...\n\n"

if ! (cd "${project_dir}" && idf.py "${idf_arguments[@]}" build) \
    > "${build_log}" 2>&1; then

    printf "ERROR: Firmware build failed.\n\n" >&2

    tail -n 40 "${build_log}" >&2

    exit 1
fi

# Generate the overall static memory report.

printf "Generating memory summary...\n"

(cd "${project_dir}" && idf.py -B "${build_dir}" size \
    --format text --output-file "${summary_report}") >/dev/null

# Generate per-component memory measurements.

printf "Generating component measurements...\n"

(cd "${project_dir}" && idf.py -B "${build_dir}" size-components \
    --format text --output-file "${components_report}") >/dev/null

# Generate source-file measurements for detailed investigation.

printf "Generating source-file measurements...\n"

(cd "${project_dir}" && idf.py -B "${build_dir}" size-files \
    --format text --output-file "${files_report}") >/dev/null

# Display the overall static memory summary.

printf "\n"
printf "Overall Memory Usage\n"
printf "====================\n\n"

cat "${summary_report}"

# Display contributions from KCT components.
#
# A linked KCT component normally appears as libkct_*.a.

printf "\n"
printf "KCT Component Memory Usage\n"
printf "==========================\n\n"

if grep -qE 'libkct_[[:alnum:]_]+\.a' "${components_report}"; then

    grep -E \
        'Archive File|libkct_[[:alnum:]_]+\.a' \
        "${components_report}"

else

    printf "No linked KCT components were found.\n"

fi

# Display the locations of the complete reports.

printf "\n"
printf "Generated Reports\n"
printf "=================\n\n"

printf "Summary:     %s\n" "${summary_report}"
printf "Components:  %s\n" "${components_report}"
printf "Source files:%s\n" " ${files_report}"
printf "Build log:   %s\n" "${build_log}"

printf "\nMemory analysis completed.\n"

# End of file.
