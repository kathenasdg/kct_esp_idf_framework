#!/bin/zsh
#
# File: test_mock_run.zsh
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
# Execute host regressions against real framework sources and deliberately small
# ESP-IDF stubs. The temporary compiler outputs are removed at process exit;
# assertions signal failures.
#

# Compile and run the framework's deterministic GNU17 host mock regression suites.
# Execute from any working directory with zsh; no ESP-IDF target toolchain is required.

set -eu

# Match the ANSI terminal colour conventions used by other framework ZSH scripts.
red_text='\033[0;31m'
yellow_text='\033[0;33m'
green_text='\033[32m'
end_colour_text='\033[0m'

# Explicitly reject sh invocation: the framework's scripts are written for ZSH.
if ! [ "${ZSH_VERSION:-}" ]
then
    printf "\n%b=== WARNING ===%b\n" "${yellow_text}" "${end_colour_text}"
    printf "\nPlease run %bzsh %s%b rather than %bsh %s%b.\n\n" \
        "${green_text}" "$0" "${end_colour_text}" \
        "${yellow_text}" "$0" "${end_colour_text}" >&2
    exit 1
fi

# Resolve paths relative to this file so the script works outside the repository.
cd -- "$(dirname -- "$0")/../.."
root_dir="$PWD"
compiler="${CC:-clang}"

# Check file headers, end markers and line widths before host testing.
python3 "$root_dir/framework_tests/check_file_style.py"
python3 "$root_dir/framework_tests/check_line_width.py"
python3 "$root_dir/framework_tests/check_api_naming.py"
python3 "$root_dir/framework_tests/check_preprocessor_policy.py"

# Keep the framework's C sources and public headers on the // comment style.
# Include all examples and host mocks, not just files compiled by this test run.
if find "$root_dir" -type f \( -name '*.c' -o -name '*.h' \) \
    -exec grep -nH -E '/\*|\*/' {} +
then
    printf "C block comments are not permitted; use // instead.\n" >&2
    exit 1
fi

if ! command -v "$compiler" >/dev/null 2>&1
then
    printf "%bERROR: host C compiler '%s' is unavailable.%b\n" \
        "${red_text}" "$compiler" "${end_colour_text}" >&2
    exit 127
fi

# Keep concurrent runs independent, and remove outputs on success or failure.
build_dir=$(mktemp -d "${TMPDIR:-/tmp}/kct-host-mock.XXXXXXXX")
trap 'rm -rf -- "$build_dir"' EXIT HUP INT TERM

# Compiler diagnostics are errors so mock drift cannot be ignored.
# Shared strict GNU17 warning profile; all test applications compile host-side.
cmake -DKCT_RESOURCE_OUTPUT="${build_dir}/generated" \
    -P "$root_dir/framework_tests/host_mock/generate_resource_configuration.cmake"
compiler_flags=(-std=gnu17 -O1 -g -Wall -Wextra -Werror -Wpedantic
    -I"${build_dir}/generated")

# Sanitise the portable code without claiming target-driver coverage.
if [[ "${KCT_TEST_SANITIZE:-0}" == "1" ]]; then
    compiler_flags+=(-fsanitize=address,undefined -fno-omit-frame-pointer)
fi
mock_include="$root_dir/framework_tests/host_mock/include"

# Exercise scheduler-managed and explicit affinity on one- and two-core configurations.
for core_count in 1 2; do
    for affinity in any 0 1; do
        task_config="$build_dir/task_${core_count}_${affinity}"
        cmake -DKCT_RESOURCE_OUTPUT="$task_config" \
            -DKCT_LVGL_FLUSH_TASK_CORE="$affinity" \
            -DKCT_AUDIO_WRITER_TASK_CORE="$affinity" \
            -DKCT_MOTION_WORKER_TASK_CORE="$affinity" \
            -P "$root_dir/framework_tests/host_mock/generate_resource_configuration.cmake"
        expected="$affinity"
        if [[ "$affinity" == "any" ]]; then expected=-1; fi
        "$compiler" -I"$task_config" "${compiler_flags[@]}" -pthread \
            -DconfigNUMBER_OF_CORES="$core_count" -I"$mock_include" \
            "$root_dir/framework_tests/host_mock/test_task_configuration.c" \
            "$root_dir/framework_tests/host_mock/audio_pcm_rtos_mock.c" \
            -o "$task_config/test"
        "$task_config/test" "$expected" "$expected" "$expected"
    done
done
if cmake -DKCT_RESOURCE_OUTPUT="$build_dir/invalid_task_core" \
    -DKCT_LVGL_FLUSH_TASK_CORE=2 \
    -P "$root_dir/framework_tests/host_mock/generate_resource_configuration.cmake" \
    > /dev/null 2>&1; then
    printf "Invalid worker affinity was accepted.\n" >&2
    exit 1
fi

printf "%b[1/15] Version metadata (%s)%b\n" "${yellow_text}" "$compiler" "${end_colour_text}"
"$compiler" "${compiler_flags[@]}" \
    -I"$root_dir" \
    -I"$root_dir/components/kct_esp_microcontrollers/include" \
    "$root_dir/framework_tests/host_mock/test_version.c" \
    -o "$build_dir/version_test"
"$build_dir/version_test"

# Both profiling implementations use the same public function contract.
for profiling in enabled disabled; do
    profiling_source=kct_esp_microcontrollers_performance_counter.c
    profiling_expected=1
    if [[ "$profiling" == "disabled" ]]; then
        profiling_source=kct_esp_microcontrollers_performance_counter_disabled.c
        profiling_expected=0
    fi
    "$compiler" "${compiler_flags[@]}" -I"$mock_include" \
        -I"$root_dir/components/kct_esp_microcontrollers/include" \
        "$root_dir/framework_tests/host_mock/test_performance_counter.c" \
        "$root_dir/components/kct_esp_microcontrollers/src/$profiling_source" \
        -o "$build_dir/performance_counter_test"
    "$build_dir/performance_counter_test" "$profiling_expected"
done

# A syntax-only compile catches missing public types and include ordering.
# Include the public display header first to catch FreeRTOS include-order errors.
printf "%b[2/15] Standalone display-controller public header and GPIO API types%b\n" \
    "${yellow_text}" "${end_colour_text}"
"$compiler" "${compiler_flags[@]}" -fsyntax-only \
    -I"$mock_include" \
    -I"$root_dir/components/kct_display_controllers/include" \
    "$root_dir/framework_tests/host_mock/test_display_controllers_public_header.c"

# Check the public GPIO fields and function signatures across all framework
# components, including APIs not otherwise called by the regression suite.
"$compiler" "${compiler_flags[@]}" -fsyntax-only \
    -I"$mock_include" \
    -I"$root_dir/components/kct_device_configuration/include" \
    -I"$root_dir/components/kct_display_controllers/include" \
    -I"$root_dir/components/kct_touch_controllers/include" \
    -I"$root_dir/components/kct_touch_display_controller/include" \
    -I"$root_dir/components/kct_esp_microcontrollers/include" \
    -I"$root_dir/components/kct_mcu_controller_boards/include" \
    -I"$root_dir/components/kct_motor_and_cnc_shields/include" \
    -I"$root_dir/components/kct_storage_controllers/include" \
    "$root_dir/framework_tests/host_mock/test_gpio_types.c" \
    "$root_dir/framework_tests/host_mock/test_structure_layout.c" \
    "$root_dir/components/kct_touch_display_controller/src/kct_touch_display_controller.c"

# No production implementation is replaced by a mock in this compile step.
# Exercise the real display/motor/CNC implementation against deterministic mocks.
printf "%b[3/15] Display, motor, CNC, and SPI regressions%b\n" \
    "${yellow_text}" "${end_colour_text}"
# Run both the opt-in native path and the default synchronous configuration.
memory_source="$root_dir/components/kct_esp_microcontrollers/src"
for native_async in ON OFF; do
    cmake -DKCT_DISPLAY_NATIVE_ASYNC="$native_async" \
        -DKCT_RESOURCE_OUTPUT="${build_dir}/generated" \
        -P "$root_dir/framework_tests/host_mock/generate_resource_configuration.cmake"
    "$compiler" "${compiler_flags[@]}" -pthread \
        -I"$mock_include" \
        -I"$root_dir/components/kct_display_controllers/include" \
        -I"$root_dir/components/kct_io_expanders/include" \
        -I"$root_dir/components/kct_esp_microcontrollers/include" \
        -I"$root_dir/components/kct_motor_and_cnc_shields/include" \
        "$root_dir/framework_tests/host_mock/test_fixes.c" \
        "$root_dir/framework_tests/host_mock/test_expander_stubs.c" \
        "$memory_source/kct_esp_microcontrollers_memory_diagnostics.c" \
        "$root_dir/components/kct_display_controllers/src/kct_display_controllers.c" \
        "$root_dir/components/kct_display_controllers/src/kct_display_controllers_protocol.c" \
        "$root_dir/components/kct_display_controllers/src/kct_display_controllers_software_spi.c" \
        "$root_dir/components/kct_display_controllers/src/kct_display_controllers_chip.c" \
        "$root_dir/components/kct_display_controllers/src/kct_display_controllers_nv3041a.c" \
        "$root_dir/components/kct_display_controllers/src/kct_display_controllers_ili6485.c" \
        "$root_dir/components/kct_display_controllers/src/kct_display_controllers_st7796s.c" \
        "$root_dir/components/kct_display_controllers/src/kct_display_controllers_co5300.c" \
        "$root_dir/components/kct_display_controllers/src/kct_display_controllers_rgb.c" \
        "$root_dir/components/kct_display_controllers/src/kct_display_controllers_qspi.c" \
        "$root_dir/components/kct_display_controllers/src/kct_display_controllers_spi.c" \
        "$root_dir/components/kct_display_controllers/src/kct_display_controllers_st7701s.c" \
        "$root_dir/components/kct_display_controllers/src/kct_display_controllers_st7262.c" \
        "$root_dir/components/kct_motor_and_cnc_shields/src/kct_motor_driver.c" \
        "$root_dir/components/kct_motor_and_cnc_shields/src/kct_cnc_shield.c" \
        "$root_dir/components/kct_motor_and_cnc_shields/src/kct_cnc_motion.c" \
        -o "$build_dir/display_motor_cnc_test"
    "$build_dir/display_motor_cnc_test"
done
# ESP-IDF defines an empty copy-encoder configuration. Empty structures
# and empty initialisers are GNU C extensions. Relax only pedantic warnings
# for this test, while retaining -Wall, -Wextra and -Werror.
"$compiler" "${compiler_flags[@]}" -Wno-pedantic \
    -I"$mock_include" \
    -I"$root_dir/components/kct_motor_and_cnc_shields/include" \
    "$root_dir/framework_tests/host_mock/test_cnc_rmt.c" \
    "$root_dir/components/kct_motor_and_cnc_shields/src/kct_cnc_motion_rmt.c" \
    -o "$build_dir/cnc_rmt_test"
"$compiler" "${compiler_flags[@]}" -Wno-pedantic \
    -I"$mock_include" \
    -I"$root_dir/components/kct_motor_and_cnc_shields/include" \
    "$root_dir/framework_tests/host_mock/test_cnc_rmt_multi.c" \
    "$root_dir/components/kct_motor_and_cnc_shields/src/kct_cnc_motion_rmt_multi.c" \
    -o "$build_dir/cnc_rmt_multi_test"
"$build_dir/cnc_rmt_multi_test"
"$build_dir/cnc_rmt_test"

# Compile the standalone motor example with strict overflow diagnostics.
# This catches implicit 32-bit-to-byte frame assignments during host checks.
"$compiler" "${compiler_flags[@]}" -Werror=overflow -fsyntax-only \
    -I"$mock_include" \
    -I"$root_dir/components/kct_motor_and_cnc_shields/include" \
    "$root_dir/userland_test_applications/motor_driver_test/main/main.c"

# Exercise GT911/FT6336U reset timing and the generic touch controller adapter.
printf "%b[4/15] GT911, FT6336U, and generic touch regressions%b\n" \
    "${yellow_text}" "${end_colour_text}"
"$compiler" "${compiler_flags[@]}" \
    -I"$mock_include" \
    -I"$root_dir/components/kct_touch_controllers/include" \
    -I"$root_dir/components/kct_device_configuration/include" \
    "$root_dir/framework_tests/host_mock/test_gt911_reset.c" \
    "$root_dir/components/kct_touch_controllers/src/kct_touch_controllers_gt911_reset.c" \
    "$root_dir/components/kct_touch_controllers/src/kct_touch_controllers_ft6336u_reset.c" \
    "$root_dir/components/kct_touch_controllers/src/kct_touch_controllers.c" \
    -o "$build_dir/touch_test"
"$build_dir/touch_test"

# Independently model CST816S and CST9220 register frames and protocol variants.
printf "%b[5/15] CST816S and CST9220 I2C and reset regressions%b\n" \
    "${yellow_text}" "${end_colour_text}"
"$compiler" "${compiler_flags[@]}" \
    -I"$mock_include" \
    -I"$root_dir/components/kct_touch_controllers/include" \
    -I"$root_dir/components/kct_device_configuration/include" \
    "$root_dir/framework_tests/host_mock/test_cst_touch.c" \
    "$root_dir/components/kct_touch_controllers/src/kct_touch_controllers.c" \
    "$root_dir/components/kct_touch_controllers/src/kct_touch_controllers_cst_reset.c" \
    -o "$build_dir/cst_touch_test"
"$build_dir/cst_touch_test"

# Build the two native generators and check the shared configuration interface
# against real, generated Guition and generic MCU-board profiles.
printf "%b[6/15] Unified device configuration and capability regressions%b\n" \
    "${yellow_text}" "${end_colour_text}"
config_dir="$root_dir/components/kct_device_configuration"
config_include="$config_dir/include"
config_common="$config_dir/tools/kct_device_configuration_yaml_common.c"
config_capabilities="$config_dir/src/kct_device_configuration_capabilities.c"
"$compiler" "${compiler_flags[@]}" -I"$config_include" \
    "$config_dir/tools/kct_device_configuration_display_controller_boards_config_generator.c" \
    "$config_common" "$config_capabilities" -o "$build_dir/display_generator"
"$compiler" "${compiler_flags[@]}" -I"$config_include" \
    "$config_dir/tools/kct_device_configuration_mcu_controller_boards_config_generator.c" \
    "$config_common" "$config_capabilities" -o "$build_dir/mcu_generator"
# Reject malformed quoting, repeated sections, tabs and missing colons.
"$compiler" "${compiler_flags[@]}" -I"$config_include" \
    "$root_dir/framework_tests/host_mock/test_yaml_subset.c" \
    "$config_common" -o "$build_dir/yaml_subset_test"
"$build_dir/yaml_subset_test"

"$build_dir/display_generator" \
    "$config_dir/devices/display_controllers/guition_jc4827w543c.yaml" \
    "$build_dir/generated_display.c"
# Exercise the new hardware four-pin display profile path as well.
# Fixture GPIOs are illustrative; no physical pinout is claimed.
"$build_dir/display_generator" \
    "$root_dir/framework_tests/host_mock/fixtures/st7796s_spi4.yaml" \
    "$build_dir/generated_spi4.c"
grep -q '"SPI4"' "$build_dir/generated_spi4.c"
grep -q '"ST7796S"' "$build_dir/generated_spi4.c"
"$build_dir/mcu_generator" \
    "$config_dir/devices/mcu_controller_boards/generic.yaml" \
    "$build_dir/generated_mcu.c"
grep -q 'ESP_NOW_AUTO' "$build_dir/generated_mcu.c"
grep -q 'WIRELESS_AUTO' "$build_dir/generated_mcu.c"
grep -q 'SD_CARD_SPI_HOST_NONE' "$build_dir/generated_mcu.c"
for field in wifi bluetooth_classic bluetooth_ble; do
    grep -q ".$field"_support "$build_dir/generated_mcu.c"
done
# A board must not claim Bluetooth Classic on an ESP32-S3.
sed 's/bluetooth_classic: not_supported/bluetooth_classic: supported/' \
    "$config_dir/devices/mcu_controller_boards/guition_jc4827w543c.yaml" \
    > "$build_dir/invalid_classic.yaml"
if "$build_dir/mcu_generator" "$build_dir/invalid_classic.yaml" \
    "$build_dir/invalid_classic.c" >/dev/null 2>&1; then
    printf 'ESP32-S3 Bluetooth Classic claim was accepted.\n' >&2
    exit 1
fi
for field in wifi bluetooth_classic bluetooth_ble; do
    sed "/^  $field: auto$/d" \
        "$config_dir/devices/mcu_controller_boards/generic.yaml" \
        > "$build_dir/missing_$field.yaml"
    if "$build_dir/mcu_generator" "$build_dir/missing_$field.yaml" \
        "$build_dir/missing_$field.c" >/dev/null 2>&1; then
        printf 'Missing %s capability was accepted.\n' "$field" >&2
        exit 1
    fi
    sed "s/^  $field: auto$/  $field: invalid/" \
        "$config_dir/devices/mcu_controller_boards/generic.yaml" \
        > "$build_dir/invalid_$field.yaml"
    if "$build_dir/mcu_generator" "$build_dir/invalid_$field.yaml" \
        "$build_dir/invalid_$field.c" >/dev/null 2>&1; then
        printf 'Invalid %s capability was accepted.\n' "$field" >&2
        exit 1
    fi
done

# Every MCU-board profile must have an explicit ESP-NOW declaration.
for profile in espduino_s3 keyestudio_esp32_s3_pro guition_jc4827w543c; do
    "$build_dir/mcu_generator" \
        "$config_dir/devices/mcu_controller_boards/$profile.yaml" \
        "$build_dir/esp_now_$profile.c"
    grep -q 'ESP_NOW_SUPPORTED' "$build_dir/esp_now_$profile.c"
    if [[ "$profile" == "espduino_s3" ]]; then
        grep -q 'SD_CARD_SPI_HOST_NONE' \
            "$build_dir/esp_now_$profile.c"
    else
        grep -q 'SD_CARD_SPI_HOST_SPI3' \
            "$build_dir/esp_now_$profile.c"
    fi
done

# Storage host selection is mandatory and must match the four SD GPIOs.
sed '/^  sd_card_spi_host: none$/d' \
    "$config_dir/devices/mcu_controller_boards/generic.yaml" \
    > "$build_dir/sd_host_missing.yaml"
if "$build_dir/mcu_generator" "$build_dir/sd_host_missing.yaml" \
    "$build_dir/sd_host_missing.c" >/dev/null 2>&1; then
    printf 'Missing SD-card SPI host was accepted.\n' >&2
    exit 1
fi
sed 's/sd_card_spi_host: none/sd_card_spi_host: unknown/' \
    "$config_dir/devices/mcu_controller_boards/generic.yaml" \
    > "$build_dir/sd_host_unknown.yaml"
if "$build_dir/mcu_generator" "$build_dir/sd_host_unknown.yaml" \
    "$build_dir/sd_host_unknown.c" >/dev/null 2>&1; then
    printf 'Unknown SD-card SPI host was accepted.\n' >&2
    exit 1
fi
sed 's/sd_card_spi_host: none/sd_card_spi_host: spi3/' \
    "$config_dir/devices/mcu_controller_boards/generic.yaml" \
    > "$build_dir/sd_host_unwired.yaml"
if "$build_dir/mcu_generator" "$build_dir/sd_host_unwired.yaml" \
    "$build_dir/sd_host_unwired.c" >/dev/null 2>&1; then
    printf 'Unwired SD-card SPI host was accepted.\n' >&2
    exit 1
fi
sed 's/sd_card_spi_host: spi3/sd_card_spi_host: none/' \
    "$config_dir/devices/mcu_controller_boards/guition_jc4827w543c.yaml" \
    > "$build_dir/sd_host_conflict.yaml"
if "$build_dir/mcu_generator" "$build_dir/sd_host_conflict.yaml" \
    "$build_dir/sd_host_conflict.c" >/dev/null 2>&1; then
    printf 'SD-card GPIOs without an SPI host were accepted.\n' >&2
    exit 1
fi

"$compiler" "${compiler_flags[@]}" \
    -I"$mock_include" -I"$config_include" \
    "$root_dir/framework_tests/host_mock/test_device_configuration.c" \
    "$config_dir/src/kct_device_configuration.c" \
    "$config_dir/src/kct_device_configuration_validation.c" \
    "$config_dir/src/kct_device_configuration_gpio.c" \
    "$config_dir/src/kct_device_configuration_pin_claims.c" \
    "$config_capabilities" \
    "$build_dir/generated_display.c" "$build_dir/generated_mcu.c" \
    -o "$build_dir/device_configuration_test"
"$build_dir/device_configuration_test"

# Exercise real audio state management against controlled standard-I2S mocks.
# The selected Guition output pins and the YAML pin planner are covered here.
"$compiler" "${compiler_flags[@]}" \
    -I"$mock_include" -I"$config_include" \
    -I"$root_dir/components/kct_audio_controllers/include" \
    "$root_dir/framework_tests/host_mock/test_audio_controllers.c" \
    "$root_dir/components/kct_audio_controllers/src/kct_audio_controllers.c" \
    "$config_dir/src/kct_device_configuration_validation.c" \
    "$config_dir/src/kct_device_configuration_gpio.c" \
    "$config_dir/src/kct_device_configuration_pin_claims.c" \
    "$config_capabilities" -o "$build_dir/audio_controller_test"
"$build_dir/audio_controller_test"

# A missing audio connection or a clash with a screen pin must stop YAML
# generation instead of silently passing an unusable physical configuration.
for change in missing_clock duplicate_output screen_conflict bad_port; do
    case "$change" in
        missing_clock)
            sed '/^  bit_clock_gpio: 42$/d' \
                "$config_dir/devices/display_controllers/guition_jc4827w543c.yaml" > "$build_dir/invalid_audio.yaml" ;;
        duplicate_output)
            sed 's/^  data_out_gpio: 41$/  data_out_gpio: 42/' \
                "$config_dir/devices/display_controllers/guition_jc4827w543c.yaml" > "$build_dir/invalid_audio.yaml" ;;
        screen_conflict)
            sed 's/^  data_out_gpio: 41$/  data_out_gpio: 45/' \
                "$config_dir/devices/display_controllers/guition_jc4827w543c.yaml" > "$build_dir/invalid_audio.yaml" ;;
        bad_port)
            sed 's/^  i2s_port: 0$/  i2s_port: 2/' \
                "$config_dir/devices/display_controllers/guition_jc4827w543c.yaml" > "$build_dir/invalid_audio.yaml" ;;
    esac
    if "$build_dir/display_generator" "$build_dir/invalid_audio.yaml" \
        "$build_dir/invalid_audio.c" >/dev/null 2>&1; then
        printf 'Invalid audio profile accepted: %s\n' "$change" >&2
        exit 1
    fi
done

# A profile can also explicitly say that ESP-NOW is unavailable.
sed 's/esp_now: auto/esp_now: not_supported/' \
    "$config_dir/devices/mcu_controller_boards/generic.yaml" \
    > "$build_dir/wireless_not_supported.yaml"
"$build_dir/mcu_generator" "$build_dir/wireless_not_supported.yaml" \
    "$build_dir/wireless_not_supported.c"
grep -q 'ESP_NOW_NOT_SUPPORTED' \
    "$build_dir/wireless_not_supported.c"

# Invalid or missing wireless declarations must fail at generation time.
sed 's/esp_now: auto/esp_now: invalid/' \
    "$config_dir/devices/mcu_controller_boards/generic.yaml" \
    > "$build_dir/invalid_wireless.yaml"
if "$build_dir/mcu_generator" "$build_dir/invalid_wireless.yaml" \
    "$build_dir/rejected_wireless.c" >/dev/null 2>&1; then
    printf 'Invalid board ESP-NOW setting was accepted.\n' >&2
    exit 1
fi
sed '/^  esp_now: auto$/d' \
    "$config_dir/devices/mcu_controller_boards/generic.yaml" \
    > "$build_dir/missing_wireless.yaml"
if "$build_dir/mcu_generator" "$build_dir/missing_wireless.yaml" \
    "$build_dir/rejected_missing_wireless.c" >/dev/null 2>&1; then
    printf 'Missing board ESP-NOW setting was accepted.\n' >&2
    exit 1
fi

# Verify the actual generated Guition MCU-board profile, not just a copied
# in-memory identity. The integrated display/board pair must validate.
"$build_dir/mcu_generator" \
    "$config_dir/devices/mcu_controller_boards/guition_jc4827w543c.yaml" \
    "$build_dir/generated_guition_mcu.c"
"$compiler" "${compiler_flags[@]}" \
    -I"$mock_include" -I"$config_include" \
    "$root_dir/framework_tests/host_mock/test_guition_board_profile.c" \
    "$config_dir/src/kct_device_configuration.c" \
    "$config_dir/src/kct_device_configuration_validation.c" \
    "$config_dir/src/kct_device_configuration_gpio.c" \
    "$config_dir/src/kct_device_configuration_pin_claims.c" \
    "$config_capabilities" \
    "$build_dir/generated_display.c" "$build_dir/generated_guition_mcu.c" \
    -o "$build_dir/guition_board_test"
"$build_dir/guition_board_test"

# The Waveshare 4B uses typed expander pins for RGB serial framing and
# an independently controlled I2S codec. Test the generated pair and strict
# pin checks before exercising its device lifecycle with mock I2C registers.
"$build_dir/display_generator" \
    "$config_dir/devices/display_controllers/waveshare_esp32_s3_touch_lcd_4b.yaml" \
    "$build_dir/generated_waveshare_display.c"
"$build_dir/mcu_generator" \
    "$config_dir/devices/mcu_controller_boards/waveshare_esp32_s3_touch_lcd_4b.yaml" \
    "$build_dir/generated_waveshare_mcu.c"
"$compiler" "${compiler_flags[@]}" \
    -I"$mock_include" -I"$config_include" \
    "$root_dir/framework_tests/host_mock/test_waveshare_board_profile.c" \
    "$config_dir/src/kct_device_configuration.c" \
    "$config_dir/src/kct_device_configuration_validation.c" \
    "$config_dir/src/kct_device_configuration_gpio.c" \
    "$config_dir/src/kct_device_configuration_pin_claims.c" \
    "$config_capabilities" \
    "$build_dir/generated_waveshare_display.c" \
    "$build_dir/generated_waveshare_mcu.c" \
    -o "$build_dir/waveshare_board_test"
"$build_dir/waveshare_board_test"
"$compiler" "${compiler_flags[@]}" \
    -I"$mock_include" -I"$config_include" \
    -I"$root_dir/components/kct_io_expanders/include" \
    -I"$root_dir/components/kct_audio_controllers/include" \
    -I"$root_dir/components/kct_display_controllers/include" \
    -I"$root_dir/components/kct_esp_microcontrollers/include" \
    "$root_dir/framework_tests/host_mock/test_waveshare_peripherals.c" \
    "$root_dir/components/kct_io_expanders/src/kct_io_expanders_tca9554.c" \
    "$root_dir/components/kct_audio_controllers/src/kct_audio_controllers_es8311.c" \
    "$root_dir/components/kct_display_controllers/src/"\
"kct_display_controllers_waveshare_4b.c" \
    -o "$build_dir/waveshare_peripherals_test"
"$build_dir/waveshare_peripherals_test"

# Invalid serial assignments and unknown ES8311 codec names must be rejected.
for invalid_change in display_serial codec_name; do
    if [[ "$invalid_change" == "display_serial" ]]; then
        sed 's/^  clock_gpio: 2 #/  clock_gpio: 9 #/' \
            "$config_dir/devices/display_controllers/"\
"waveshare_esp32_s3_touch_lcd_4b.yaml" \
            > "$build_dir/invalid_waveshare.yaml"
    else
        sed 's/^  codec: ES8311$/  codec: unsupported/' \
            "$config_dir/devices/display_controllers/"\
"waveshare_esp32_s3_touch_lcd_4b.yaml" \
            > "$build_dir/invalid_waveshare.yaml"
    fi
    if "$build_dir/display_generator" "$build_dir/invalid_waveshare.yaml" \
        "$build_dir/invalid_waveshare.c" >/dev/null 2>&1; then
        printf 'Invalid Waveshare %s configuration was accepted.\n' \
            "$invalid_change" >&2
        exit 1
    fi
done

# Validate CMake's early integrated-profile pairing guard. Only the two
# mismatched named boards must be refused; unknown/generic remains allowed.
profile_check="$config_dir/tools/kct_device_configuration_profile_pair_check.cmake"
display_yaml="$config_dir/devices/display_controllers/guition_jc4827w543c.yaml"

for board_profile in generic guition_jc4827w543c; do
    cmake \
        -D"KCT_DEVICE_CONFIGURATION_DEVICE=guition_jc4827w543c" \
        -D"KCT_MCU_CONTROLLER_BOARDS_DEVICE=$board_profile" \
        -D"_kct_display_controller_boards_yaml=$display_yaml" \
        -P "$profile_check" >"$build_dir/cmake_profile.log" 2>&1
done

# A non-integrated display template may be used with a separate named board.
cmake \
    -D"KCT_DEVICE_CONFIGURATION_DEVICE=generic" \
    -D"KCT_MCU_CONTROLLER_BOARDS_DEVICE=keyestudio_esp32_s3_pro" \
    -D"_kct_display_controller_boards_yaml=$config_dir/devices/display_controllers/generic.yaml" \
    -P "$profile_check" >"$build_dir/cmake_profile.log" 2>&1

for board_profile in espduino_s3 keyestudio_esp32_s3_pro; do
    if cmake \
        -D"KCT_DEVICE_CONFIGURATION_DEVICE=guition_jc4827w543c" \
        -D"KCT_MCU_CONTROLLER_BOARDS_DEVICE=$board_profile" \
        -D"_kct_display_controller_boards_yaml=$display_yaml" \
        -P "$profile_check" >"$build_dir/cmake_profile.log" 2>&1; then
        printf "Rejected board '%s' unexpectedly passed CMake profile validation.\n" \
            "$board_profile" >&2
        exit 1
    fi
    grep -q "Incompatible KCT device profiles" "$build_dir/cmake_profile.log"
done

# Exercise the actual microcontroller and controller-board implementations against
# deterministic ESP-IDF chip, flash, heap, GPIO and companion mocks.
printf "%b[7/15] Hardware discovery, memory verification and probe regressions%b\n" \
    "${yellow_text}" "${end_colour_text}"
"$compiler" "${compiler_flags[@]}" \
    -I"$mock_include" \
    -I"$config_include" \
    -I"$root_dir/components/kct_esp_microcontrollers/include" \
    -I"$root_dir/components/kct_mcu_controller_boards/include" \
    "$root_dir/framework_tests/host_mock/test_microcontroller_discovery.c" \
    "$root_dir/components/kct_esp_microcontrollers/src/kct_esp_microcontrollers.c" \
    "$root_dir/components/kct_esp_microcontrollers/src/kct_esp_microcontrollers_memory_diagnostics.c" \
    "$root_dir/components/kct_mcu_controller_boards/src/kct_mcu_controller_boards.c" \
    "$config_dir/src/kct_device_configuration.c" \
    "$config_dir/src/kct_device_configuration_validation.c" \
    "$config_dir/src/kct_device_configuration_gpio.c" \
    "$config_dir/src/kct_device_configuration_pin_claims.c" \
    "$config_capabilities" \
    "$build_dir/generated_display.c" "$build_dir/generated_guition_mcu.c" \
    -o "$build_dir/hardware_discovery_test"
"$build_dir/hardware_discovery_test"

# Test the simple board-level ESP-NOW report separately from the driver.
# The board's YAML declaration must never be confused with runtime readiness.
"$compiler" "${compiler_flags[@]}" \
    -I"$mock_include" \
    -I"$config_include" \
    -I"$root_dir/components/kct_esp_microcontrollers/include" \
    -I"$root_dir/components/kct_mcu_controller_boards/include" \
    "$root_dir/framework_tests/host_mock/test_board_esp_now.c" \
    "$root_dir/components/kct_mcu_controller_boards/src/"\
"kct_mcu_controller_boards_esp_now.c" \
    -o "$build_dir/board_esp_now_test"
"$build_dir/board_esp_now_test"

# Select the same concrete radio implementations as the component CMake.
# Each combination links a single implementation for every public query;
# test_wireless checks inclusion at runtime, without #if or #ifdef branches.
radio_source="$root_dir/components/kct_esp_microcontrollers/src"
for radio_build in full classic wifi_only ble_only classic_only disabled no_radio; do
    radio_sources=("$radio_source/kct_esp_microcontrollers_wireless.c")
    radio_expected=(0 0 0)
    if [[ "$radio_build" == "full" ]]; then
        radio_expected=(1 0 1)
    elif [[ "$radio_build" == "classic" ]]; then
        radio_expected=(1 1 1)
    elif [[ "$radio_build" == "wifi_only" ]]; then
        radio_expected=(1 0 0)
    elif [[ "$radio_build" == "ble_only" ]]; then
        radio_expected=(0 0 1)
    elif [[ "$radio_build" == "classic_only" ]]; then
        radio_expected=(0 1 0)
    fi
    if [[ "${radio_expected[1]}" == "1" ]]; then
        radio_sources+=("$radio_source/kct_esp_microcontrollers_wireless_wifi.c")
    else
        radio_sources+=("$radio_source/kct_esp_microcontrollers_wireless_wifi_unavailable.c")
    fi
    if [[ "${radio_expected[2]}" == "1" ]]; then
        radio_sources+=("$radio_source/kct_esp_microcontrollers_wireless_classic.c")
    else
        radio_sources+=("$radio_source/kct_esp_microcontrollers_wireless_classic_unavailable.c")
    fi
    if [[ "${radio_expected[3]}" == "1" ]]; then
        radio_sources+=("$radio_source/kct_esp_microcontrollers_wireless_ble.c")
    else
        radio_sources+=("$radio_source/kct_esp_microcontrollers_wireless_ble_unavailable.c")
    fi
    if [[ "${radio_expected[2]}" == "1" ||
        "${radio_expected[3]}" == "1" ]]; then
        radio_sources+=("$radio_source/kct_esp_microcontrollers_wireless_bluetooth.c")
    fi
    "$compiler" "${compiler_flags[@]}" \
        -I"$mock_include" \
        -I"$root_dir/components/kct_esp_microcontrollers/include" \
        "$root_dir/framework_tests/host_mock/test_wireless.c" \
        "${radio_sources[@]}" \
        -o "$build_dir/wireless_$radio_build"
    "$build_dir/wireless_$radio_build" "${radio_expected[@]}"
done

"$compiler" "${compiler_flags[@]}" \
    -I"$mock_include" -I"$config_include" \
    -I"$root_dir/components/kct_esp_microcontrollers/include" \
    -I"$root_dir/components/kct_mcu_controller_boards/include" \
    "$root_dir/framework_tests/host_mock/test_board_wireless.c" \
    "$root_dir/components/kct_mcu_controller_boards/src/"\
"kct_mcu_controller_boards_wireless.c" \
    -o "$build_dir/board_wireless_test"
"$build_dir/board_wireless_test"

# ESP-NOW uses two build-selected implementations rather than C source
# preprocessor branches. Exercise both implementations independently:
# Wi-Fi-enabled targets query the driver; unavailable targets never link it.
printf "ESP-NOW compile and runtime capability checks\n"
"$compiler" "${compiler_flags[@]}" \
    -I"$mock_include" \
    -I"$root_dir/components/kct_esp_microcontrollers/include" \
    "$root_dir/framework_tests/host_mock/test_esp_now.c" \
    "$root_dir/components/kct_esp_microcontrollers/src/"\
"kct_esp_microcontrollers_esp_now.c" \
    "$root_dir/components/kct_esp_microcontrollers/src/"\
"kct_esp_microcontrollers_esp_now_status.c" \
    -o "$build_dir/esp_now_enabled_test"
"$build_dir/esp_now_enabled_test"
"$compiler" "${compiler_flags[@]}" \
    -I"$mock_include" \
    -I"$root_dir/components/kct_esp_microcontrollers/include" \
    "$root_dir/framework_tests/host_mock/test_esp_now_unavailable.c" \
    "$root_dir/components/kct_esp_microcontrollers/src/"\
"kct_esp_microcontrollers_esp_now_unavailable.c" \
    "$root_dir/components/kct_esp_microcontrollers/src/"\
"kct_esp_microcontrollers_esp_now_status.c" \
    -o "$build_dir/esp_now_unavailable_test"
"$build_dir/esp_now_unavailable_test"

# Ensure ESP-IDF selects exactly one ESP-NOW implementation for the
# target's local Wi-Fi capabilities, without a radio dependency on stubs.
cmake -P "$root_dir/framework_tests/host_mock/"\
"test_esp_now_build_selection.cmake"

# CMake tests use a project stub for the existing and new examples.
# top-level examples can be checked without an installed target toolchain.
printf "%b[8/15] Debug/Release CMake build configuration regressions%b\n" \
    "${yellow_text}" "${end_colour_text}"
# Keep CMake's generated trees in the runner's temporary directory.
# The repository must remain clean after a host regression run.
(cd "$build_dir" &&
    cmake -P "$root_dir/framework_tests/host_mock/test_build_configuration.cmake")

# Run the real build scripts against a harmless idf.py substitute.
# Check build-directory reuse and the optional clean build mode.
python3 "$root_dir/framework_tests/host_mock/test_build_speed_scripts.py"

# Verify YAML-to-driver translation, one-call setup, backlight and cleanup.
printf "%b[9/15] YAML-driven application initialisation%b\n" \
    "${yellow_text}" "${end_colour_text}"
"$compiler" "${compiler_flags[@]}" \
    -I"$mock_include" \
    -I"$config_include" \
    -I"$root_dir/components/kct_display_controllers/include" \
    "$root_dir/framework_tests/host_mock/test_application_profiles.c" \
    "$root_dir/components/kct_display_controllers/src/kct_display_controllers_build_profile.c" \
    -o "$build_dir/application_profiles_test"
"$build_dir/application_profiles_test"
"$compiler" "${compiler_flags[@]}" \
    -ffunction-sections -fdata-sections \
    -I"$mock_include" \
    -I"$config_include" \
    -I"$root_dir/components/kct_display_controllers/include" \
    -I"$root_dir/components/kct_touch_controllers/include" \
    -I"$root_dir/components/kct_touch_display_controller/include" \
    -I"$root_dir/components/kct_esp_microcontrollers/include" \
    "$root_dir/framework_tests/host_mock/test_touch_display_profile.c" \
    "$root_dir/components/kct_touch_display_controller/src/kct_touch_display_controller.c" \
    -Wl,--gc-sections \
    -o "$build_dir/touch_display_profile_test"
"$build_dir/touch_display_profile_test"

# Verify the simplified profile API and that release of an owned I2C bus is
# never attempted while its device remains registered.
printf "%b[10/15] Minimal application configuration and touch lifecycle%b\n" \
    "${yellow_text}" "${end_colour_text}"
"$compiler" "${compiler_flags[@]}" \
    -I"$mock_include" \
    -I"$root_dir/components/kct_touch_controllers/include" \
    -I"$root_dir/components/kct_io_expanders/include" \
    -I"$root_dir/components/kct_device_configuration/include" \
    "$root_dir/framework_tests/host_mock/test_touch_profile_lifecycle.c" \
    "$root_dir/framework_tests/host_mock/test_expander_stubs.c" \
    "$root_dir/components/kct_touch_controllers/src/kct_touch_controllers_profile.c" \
    -o "$build_dir/touch_profile_lifecycle_test"
"$build_dir/touch_profile_lifecycle_test"

"$compiler" "${compiler_flags[@]}" \
    -ffunction-sections -fdata-sections -Wl,--gc-sections \
    -I"$mock_include" \
    -I"$root_dir/components/kct_motor_and_cnc_shields/include" \
    "$root_dir/framework_tests/host_mock/test_configuration_defaults.c" \
    "$root_dir/components/kct_motor_and_cnc_shields/src/kct_motor_driver.c" \
    "$root_dir/components/kct_motor_and_cnc_shields/src/kct_cnc_shield.c" \
    "$root_dir/components/kct_motor_and_cnc_shields/src/kct_cnc_motion.c" \
    -o "$build_dir/configuration_defaults_test"
"$build_dir/configuration_defaults_test"

# Compile eight non-LVGL application entry points with strict warnings.
# supporting component implementations are tested in the groups above.
for example in \
    cnc_shield_test display_controller_test mcu_controller_board_test \
    microcontroller_detection_test motor_driver_test touch_controller_test \
    display_touch_and_sdcard_controller_test sdcard_test; do
    "$compiler" "${compiler_flags[@]}" -fsyntax-only \
        -I"$mock_include" \
        -I"$config_include" \
        -I"$root_dir/components/kct_display_controllers/include" \
        -I"$root_dir/components/kct_touch_controllers/include" \
        -I"$root_dir/components/kct_touch_display_controller/include" \
        -I"$root_dir/components/kct_esp_microcontrollers/include" \
        -I"$root_dir/components/kct_mcu_controller_boards/include" \
        -I"$root_dir/components/kct_motor_and_cnc_shields/include" \
        -I"$root_dir/components/kct_storage_controllers/include" \
        -I"$root_dir/components/kct_device_session/include" \
        -I"$root_dir/components/kct_motion_control/include" \
        "$root_dir/userland_test_applications/$example/main/main.c"
done

# The visual motion example runs control updates and LVGL on different
# tasks. Compile the actual UI code and test one-second sampling separately.
"$compiler" "${compiler_flags[@]}" -fsyntax-only \
    -I"$mock_include" \
    -I"$config_include" \
    -I"$root_dir/framework_tests/host_mock/lvgl/include" \
    -I"$root_dir/components/kct_device_configuration/include" \
    -I"$root_dir/components/kct_display_controllers/include" \
    -I"$root_dir/components/kct_esp_microcontrollers/include" \
    -I"$root_dir/components/kct_touch_controllers/include" \
    -I"$root_dir/components/kct_touch_display_controller/include" \
    -I"$root_dir/components/kct_storage_controllers/include" \
    -I"$root_dir/components/kct_device_session/include" \
    -I"$root_dir/components/kct_lvgl_system/include" \
    -I"$root_dir/components/kct_motion_control/include" \
    -I"$root_dir/userland_test_applications/motion_control_test/main" \
    "$root_dir/userland_test_applications/motion_control_test/main/main.c"
"$compiler" "${compiler_flags[@]}" \
    -I"$root_dir/userland_test_applications/motion_control_test/main" \
    "$root_dir/framework_tests/host_mock/test_motion_visual_sample.c" \
    "$root_dir/userland_test_applications/motion_control_test/main/"\
"motion_visual_sample.c" -o "$build_dir/motion_visual_sample_test"
"$build_dir/motion_visual_sample_test"
# The mechanical box sections and flat indicator use one geometry model.
# Check both signs and endpoint clamping without requiring LVGL hardware.
"$compiler" "${compiler_flags[@]}" \
    -I"$root_dir/userland_test_applications/motion_control_test/main" \
    "$root_dir/framework_tests/host_mock/test_motion_wrist_illustration.c" \
    "$root_dir/userland_test_applications/motion_control_test/main/"\
"motion_wrist_illustration.c" -lm \
    -o "$build_dir/motion_wrist_illustration_test"
"$build_dir/motion_wrist_illustration_test"

# Exercise both real display applications with mocked panel dimensions.
# Verify full-screen RGB coverage, drawing errors and invalid geometry.
for example in display_controller_test \
    display_touch_and_sdcard_controller_test; do
    if [[ "$example" == "display_controller_test" ]]; then
        entry_point="display_only_application"
    else
        entry_point="integrated_application"
    fi
    "$compiler" "${compiler_flags[@]}" -D"app_main=$entry_point" \
        -I"$mock_include" \
        -I"$root_dir/components/kct_device_configuration/include" \
        -I"$root_dir/components/kct_display_controllers/include" \
        -I"$root_dir/components/kct_esp_microcontrollers/include" \
        -I"$root_dir/components/kct_touch_controllers/include" \
        -I"$root_dir/components/kct_touch_display_controller/include" \
        -I"$root_dir/components/kct_storage_controllers/include" \
        -I"$root_dir/components/kct_device_session/include" \
        -c "$root_dir/userland_test_applications/$example/main/main.c" \
        -o "$build_dir/$example.o"
done
"$compiler" "${compiler_flags[@]}" \
    -I"$mock_include" \
    -I"$root_dir/components/kct_device_configuration/include" \
    -I"$root_dir/components/kct_display_controllers/include" \
    -I"$root_dir/components/kct_esp_microcontrollers/include" \
    -I"$root_dir/components/kct_touch_controllers/include" \
    -I"$root_dir/components/kct_touch_display_controller/include" \
    -I"$root_dir/components/kct_storage_controllers/include" \
    -I"$root_dir/components/kct_device_session/include" \
    "$root_dir/framework_tests/host_mock/test_application_rgb_bands.c" \
    "$build_dir/display_controller_test.o" \
    "$build_dir/display_touch_and_sdcard_controller_test.o" \
    -o "$build_dir/rgb_bands_test"
"$build_dir/rgb_bands_test"

# Check the actual embedded WAV file against a fake I2S write channel.
# Cover correct transfer, partial writes, stalled DMA and malformed headers.
"$compiler" "${compiler_flags[@]}" -pthread \
    -I"$mock_include" \
    -I"$root_dir/components/kct_device_configuration/include" \
    -I"$root_dir/components/kct_audio_controllers/include" \
    -I"$root_dir/userland_test_applications/"\
"display_and_audio_controller_test/main" \
    "$root_dir/framework_tests/host_mock/test_application_audio_wav.c" \
    "$root_dir/framework_tests/host_mock/audio_pcm_rtos_mock.c" \
    "$root_dir/userland_test_applications/"\
"display_and_audio_controller_test/main/audio_pcm_buffer.c" \
    "$root_dir/userland_test_applications/"\
"display_and_audio_controller_test/main/audio_wav.c" \
    -o "$build_dir/application_audio_wav_test"
"$build_dir/application_audio_wav_test" \
    "$root_dir/userland_test_applications/"\
"display_and_audio_controller_test/main/test_chime.wav"

# Feed both real compressed fixtures through the application decoder using
# controlled codec and I2S mocks, including incomplete and failed transfers.
"$compiler" "${compiler_flags[@]}" -pthread \
    -I"$mock_include" \
    -I"$root_dir/components/kct_device_configuration/include" \
    -I"$root_dir/components/kct_audio_controllers/include" \
    -I"$root_dir/userland_test_applications/"\
"display_and_audio_controller_test/main" \
    "$root_dir/framework_tests/host_mock/"\
"test_application_audio_compressed.c" \
    "$root_dir/framework_tests/host_mock/audio_pcm_rtos_mock.c" \
    "$root_dir/userland_test_applications/"\
"display_and_audio_controller_test/main/audio_pcm_buffer.c" \
    "$root_dir/userland_test_applications/"\
"display_and_audio_controller_test/main/audio_compressed.c" \
    -o "$build_dir/application_audio_compressed_test"
"$build_dir/application_audio_compressed_test" \
    "$root_dir/userland_test_applications/"\
"display_and_audio_controller_test/main/test_chime.mp3" \
    "$root_dir/userland_test_applications/"\
"display_and_audio_controller_test/main/test_chime.ogg"

# Catch missing public includes in the integrated application entry point.
"$compiler" "${compiler_flags[@]}" -fsyntax-only \
    -I"$mock_include" \
    -I"$root_dir/components/kct_device_configuration/include" \
    -I"$root_dir/components/kct_display_controllers/include" \
    -I"$root_dir/components/kct_audio_controllers/include" \
    -I"$root_dir/userland_test_applications/"\
"display_and_audio_controller_test/main" \
    "$root_dir/userland_test_applications/"\
"display_and_audio_controller_test/main/main.c"

# Check the new beginner-friendly USB test with USB-specific FreeRTOS mocks.
"$compiler" "${compiler_flags[@]}" -fsyntax-only \
    -I"$root_dir/framework_tests/host_mock/usb/include" \
    -I"$mock_include" \
    -I"$root_dir/components/kct_storage_controllers/include" \
    "$root_dir/userland_test_applications/usb_storage_test/main/main.c"

# Check real SD-card implementation logic with a fake ESP-IDF SPI/FAT layer.
printf "%b[11/15] SD-card GPIO, mount ownership and text file operations%b\n" \
    "${yellow_text}" "${end_colour_text}"
"$compiler" "${compiler_flags[@]}" \
    -I"$mock_include" \
    -I"$root_dir/components/kct_device_configuration/include" \
    -I"$root_dir/components/kct_storage_controllers/include" \
    "$root_dir/framework_tests/host_mock/test_storage_sdcard.c" \
    "$root_dir/components/kct_storage_controllers/src/kct_storage_controllers.c" \
    "$root_dir/components/kct_storage_controllers/src/kct_storage_controllers_sdcard.c" \
    -o "$build_dir/storage_sdcard_test"
"$build_dir/storage_sdcard_test"
"$compiler" "${compiler_flags[@]}" \
    -I"$mock_include" \
    -I"$root_dir/framework_tests/host_mock/nvs/include" \
    -I"$root_dir/components/kct_storage_controllers/include" \
    "$root_dir/framework_tests/host_mock/test_settings.c" \
    "$root_dir/components/kct_storage_controllers/src/"\
"kct_storage_controllers_settings.c" \
    -o "$build_dir/settings_test"
"$build_dir/settings_test"

# Exercise optional profile sessions, touch events and memory budgets.
printf "%b[12/15] Simple device session and memory helpers%b\n" \
    "${yellow_text}" "${end_colour_text}"
"$compiler" "${compiler_flags[@]}" \
    -ffunction-sections -fdata-sections -Wl,--gc-sections \
    -I"$mock_include" \
    -I"$root_dir/components/kct_device_configuration/include" \
    -I"$root_dir/components/kct_esp_microcontrollers/include" \
    -I"$root_dir/components/kct_display_controllers/include" \
    -I"$root_dir/components/kct_touch_controllers/include" \
    -I"$root_dir/components/kct_touch_display_controller/include" \
    -I"$root_dir/components/kct_storage_controllers/include" \
    -I"$root_dir/components/kct_device_session/include" \
    "$root_dir/framework_tests/host_mock/test_release_extensions.c" \
    "$root_dir/components/kct_device_session/src/kct_device_session.c" \
    "$root_dir/components/kct_touch_controllers/src/"\
"kct_touch_controllers_events.c" \
    "$root_dir/components/kct_esp_microcontrollers/src/"\
"kct_esp_microcontrollers_memory_diagnostics.c" \
    -o "$build_dir/release_extensions_test"
"$build_dir/release_extensions_test"

# Test the new bounded motion planner without any motors or target hardware.
printf "%b[13/15] Joint motion, two-link geometry and biped guards%b\n" \
    "${yellow_text}" "${end_colour_text}"
"$compiler" "${compiler_flags[@]}" \
    -I"$mock_include" \
    -I"$root_dir/components/kct_motion_control/include" \
    "$root_dir/framework_tests/host_mock/test_motion_control.c" \
    "$root_dir/components/kct_motion_control/src/kct_motion_control.c" \
    "$root_dir/components/kct_motion_control/src/kct_motion_kinematics.c" \
    -lm -o "$build_dir/motion_test"
"$build_dir/motion_test"

# Verify the LVGL 9 adapter with a small mock of the official LVGL API.
# Check pixel handoff, touch states, coloured buttons and memory cleanup.
printf "%b[14/15] LVGL 9 graphics and touch integration%b\n" \
    "${yellow_text}" "${end_colour_text}"
"$compiler" "${compiler_flags[@]}" \
    -I"$root_dir/framework_tests/host_mock/lvgl/include" \
    -I"$mock_include" \
    -I"$root_dir/components/kct_device_configuration/include" \
    -I"$root_dir/components/kct_esp_microcontrollers/include" \
    -I"$root_dir/components/kct_display_controllers/include" \
    -I"$root_dir/components/kct_touch_controllers/include" \
    -I"$root_dir/components/kct_touch_display_controller/include" \
    -I"$root_dir/components/kct_lvgl_system/include" \
    "$root_dir/framework_tests/host_mock/test_lvgl.c" \
    "$root_dir/components/kct_lvgl_system/src/kct_lvgl_system.c" \
    "$root_dir/components/kct_lvgl_system/src/kct_lvgl_system_flush_sync.c" \
    -o "$build_dir/lvgl_test"
"$build_dir/lvgl_test"

# Exercise the separately compiled worker and its ownership lifecycle.
cmake -DKCT_RESOURCE_OUTPUT="${build_dir}/generated_async" \
    -DKCT_LVGL_ASYNC_FLUSH=ON \
    -P "$root_dir/framework_tests/host_mock/generate_resource_configuration.cmake"
"$compiler" -I"$build_dir/generated_async" "${compiler_flags[@]}" -pthread \
    -I"$root_dir/framework_tests/host_mock/lvgl/include" \
    -I"$mock_include" \
    -I"$root_dir/components/kct_device_configuration/include" \
    -I"$root_dir/components/kct_esp_microcontrollers/include" \
    -I"$root_dir/components/kct_display_controllers/include" \
    -I"$root_dir/components/kct_touch_controllers/include" \
    -I"$root_dir/components/kct_touch_display_controller/include" \
    -I"$root_dir/components/kct_lvgl_system/include" \
    "$root_dir/framework_tests/host_mock/test_lvgl.c" \
    "$root_dir/components/kct_lvgl_system/src/kct_lvgl_system.c" \
    "$root_dir/components/kct_lvgl_system/src/kct_lvgl_system_flush_async.c" \
    "$root_dir/framework_tests/host_mock/audio_pcm_rtos_mock.c" \
    -o "$build_dir/lvgl_async_test"
"$build_dir/lvgl_async_test"

# Exercise direct native DMA flushing and its worker fallback.
cmake -DKCT_RESOURCE_OUTPUT="${build_dir}/generated_native_lvgl" \
    -DKCT_LVGL_ASYNC_FLUSH=ON -DKCT_DISPLAY_NATIVE_ASYNC=ON \
    -P "$root_dir/framework_tests/host_mock/generate_resource_configuration.cmake"
"$compiler" -I"$build_dir/generated_native_lvgl" "${compiler_flags[@]}" -pthread \
    -I"$root_dir/framework_tests/host_mock/lvgl/include" \
    -I"$mock_include" \
    -I"$root_dir/components/kct_device_configuration/include" \
    -I"$root_dir/components/kct_esp_microcontrollers/include" \
    -I"$root_dir/components/kct_display_controllers/include" \
    -I"$root_dir/components/kct_touch_controllers/include" \
    -I"$root_dir/components/kct_touch_display_controller/include" \
    -I"$root_dir/components/kct_lvgl_system/include" \
    "$root_dir/framework_tests/host_mock/test_lvgl.c" \
    "$root_dir/components/kct_lvgl_system/src/kct_lvgl_system.c" \
    "$root_dir/components/kct_lvgl_system/src/kct_lvgl_system_flush_async.c" \
    "$root_dir/framework_tests/host_mock/audio_pcm_rtos_mock.c" \
    -o "$build_dir/lvgl_native_test"
"$build_dir/lvgl_native_test"

# Check the real STOP application against the same LVGL 9 API mock.
"$compiler" "${compiler_flags[@]}" -fsyntax-only \
    -I"$root_dir/framework_tests/host_mock/lvgl/include" \
    -I"$mock_include" \
    -I"$root_dir/components/kct_device_configuration/include" \
    -I"$root_dir/components/kct_esp_microcontrollers/include" \
    -I"$root_dir/components/kct_display_controllers/include" \
    -I"$root_dir/components/kct_touch_controllers/include" \
    -I"$root_dir/components/kct_touch_display_controller/include" \
    -I"$root_dir/components/kct_storage_controllers/include" \
    -I"$root_dir/components/kct_device_session/include" \
    -I"$root_dir/components/kct_lvgl_system/include" \
    "$root_dir/userland_test_applications/lvgl_stop_button_test/main/main.c"

# The larger LVGL showcase must compile against the LVGL 9 API mock.
# Its standalone FPS logic also runs as a deterministic unit test.
"$compiler" "${compiler_flags[@]}" -fsyntax-only \
    -I"$root_dir/framework_tests/host_mock/lvgl/include" \
    -I"$mock_include" \
    -I"$root_dir/components/kct_device_configuration/include" \
    -I"$root_dir/components/kct_esp_microcontrollers/include" \
    -I"$root_dir/components/kct_display_controllers/include" \
    -I"$root_dir/components/kct_touch_controllers/include" \
    -I"$root_dir/components/kct_touch_display_controller/include" \
    -I"$root_dir/components/kct_storage_controllers/include" \
    -I"$root_dir/components/kct_device_session/include" \
    -I"$root_dir/components/kct_lvgl_system/include" \
    "$root_dir/userland_test_applications/lvgl_gui_overkill/main/main.c"
"$compiler" "${compiler_flags[@]}" \
    -I"$root_dir/userland_test_applications/lvgl_gui_overkill/main" \
    "$root_dir/framework_tests/host_mock/test_overkill_fps.c" \
    "$root_dir/userland_test_applications/lvgl_gui_overkill/"\
"main/overkill_fps.c" \
    -o "$build_dir/overkill_fps_test"
"$build_dir/overkill_fps_test"

# Check Colorworks against the same LVGL 9 API and test its time model
# independently: no display, delays or hardware are needed for these tests.
"$compiler" "${compiler_flags[@]}" -fsyntax-only \
    -I"$root_dir/framework_tests/host_mock/lvgl/include" \
    -I"$mock_include" \
    -I"$root_dir/components/kct_device_configuration/include" \
    -I"$root_dir/components/kct_esp_microcontrollers/include" \
    -I"$root_dir/components/kct_display_controllers/include" \
    -I"$root_dir/components/kct_touch_controllers/include" \
    -I"$root_dir/components/kct_touch_display_controller/include" \
    -I"$root_dir/components/kct_storage_controllers/include" \
    -I"$root_dir/components/kct_device_session/include" \
    -I"$root_dir/components/kct_lvgl_system/include" \
    -I"$root_dir/userland_test_applications/lvgl_colorworks/main" \
    "$root_dir/userland_test_applications/lvgl_colorworks/main/main.c"
"$compiler" "${compiler_flags[@]}" \
    -I"$root_dir/userland_test_applications/lvgl_colorworks/main" \
    "$root_dir/framework_tests/host_mock/test_colorworks_animation.c" \
    "$root_dir/userland_test_applications/lvgl_colorworks/"\
"main/colorworks_animation.c" \
    -o "$build_dir/colorworks_animation_test"
"$build_dir/colorworks_animation_test"

# Exercise the actual USB OTG backend against simulated insertion and
# removal, mount failures and real host filesystem read/write operations.
printf "%b[15/15] USB OTG MSC mount and file regressions%b\n" \
    "${yellow_text}" "${end_colour_text}"
"$compiler" "${compiler_flags[@]}" -pthread \
    -I"$root_dir/framework_tests/host_mock/usb/include" \
    -I"$mock_include" \
    -I"$root_dir/components/kct_storage_controllers/include" \
    "$root_dir/framework_tests/host_mock/test_storage_usb.c" \
    "$root_dir/components/kct_storage_controllers/src/"\
"kct_storage_controllers_usb.c" \
    -o "$build_dir/storage_usb_test"
"$build_dir/storage_usb_test"

printf "%bPASS: all host mock regressions completed with %s.%b\n" \
    "${green_text}" "$compiler" "${end_colour_text}"

# End of file.
