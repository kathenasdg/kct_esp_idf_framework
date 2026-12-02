#!/usr/bin/env python3
#
# File: test_build_speed_scripts.py
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
#

"""Check that build scripts avoid unnecessary full rebuilds.

An artificial idf.py records commands without requiring an ESP32 toolchain.
It records whether a previous build has left an output file in each tree.
"""

import shlex
import os
from pathlib import Path
import shutil
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[2]


# The test creates its own idf.py in a temporary location. That command
# records the build tree and creates a harmless marker after each build.
# Record requested commands rather than starting the Espressif build tool.
MOCK_IDF = """#!/bin/sh
# A fast fake build command. Only source and output directories matter.
build=''
previous=0
should_build=0
args="$*"
while [ "$#" -gt 0 ]; do
    if [ "$1" = '-B' ]; then
        build="$2"
        shift
    fi
    if [ "$1" = 'build' ]; then
        should_build=1
    fi
    shift
done
if [ -f "$build/previous_build.txt" ]; then
    previous=1
fi
printf '%s|%s|%s\n' "$args" "$previous" \
    "${IDF_CCACHE_ENABLE:-}" >> "$KCT_BUILD_TEST_LOG"
if [ "$should_build" -eq 1 ] && \
   [ "${KCT_BUILD_TEST_NO_WRITE:-0}" != '1' ]; then
    mkdir -p "$build"
    printf 'built\n' > "$build/previous_build.txt"
fi
"""


# Replace idf.py with a recording fake to verify build reuse and configuration
# isolation. Build commands are inspected, not sent to a microcontroller.
def run_script(script: Path, tools: Path, log: Path, extra: dict) -> list:
    """Run the real script using a fake target builder."""
    environment = os.environ.copy()
    environment.update(extra)
    environment['PATH'] = str(tools) + os.pathsep + environment['PATH']
    environment['KCT_BUILD_TEST_LOG'] = str(log)
    environment.pop('IDF_CCACHE_ENABLE', None)

    # Prefer genuine Zsh. Bash can exercise the common syntax if Zsh is not
    # present, but that fallback is not a Zsh compatibility certificate.
    if shutil.which('zsh'):
        shell = 'zsh'
    else:
        shell = 'bash'
        environment['ZSH_VERSION'] = 'host-test-fallback'

    result = subprocess.run(
        [shell, str(script)],
        cwd=ROOT,
        env=environment,
        capture_output=True,
        text=True,
        check=False,
    )
    if result.returncode != 0:
        raise AssertionError(result.stdout + '\n' + result.stderr)
    entries = []
    for line in log.read_text().splitlines():
        args, previous, ccache = line.split('|')
        entries.append({
            'args': shlex.split(args),
            'already_built': previous == '1',
            'ccache': ccache,
        })
    return entries


# One matrix contains projects, modes and all six supported profile pairs.
def check_matrix(entries: list, clean: bool) -> None:
    """Check every profile is passed while build trees remain independent."""
    assert len(entries) == 120, len(entries)
    paths = {}
    for entry in entries:
        args = entry['args']
        assert 'build' in args
        assert '-DIDF_TARGET=esp32s3' in args
        assert not any('set-target' in arg for arg in args)
        assert entry['ccache'] == '1'
        build = Path(args[args.index('-B') + 1])
        project = Path(args[args.index('-C') + 1]).name
        mode = next(arg.split('=', 1)[1] for arg in args
                    if arg.startswith('-DKCT_BUILD_TYPE='))
        display = next(arg.split('=', 1)[1] for arg in args
                       if arg.startswith('-DKCT_DEVICE_CONFIGURATION_DEVICE='))
        board = next(arg.split('=', 1)[1] for arg in args
                     if arg.startswith('-DKCT_MCU_CONTROLLER_BOARDS_DEVICE='))
        assert build.name == project + '_' + mode
        paths.setdefault(str(build), []).append((display, board, entry))

    # A project has one build tree for each mode, and six profile choices.
    assert len(paths) == 20
    expected = [
        ('guition_jc4827w543c', 'generic'),
        ('guition_jc4827w543c', 'guition_jc4827w543c'),
        ('generic', 'generic'),
        ('generic', 'guition_jc4827w543c'),
        ('generic', 'espduino_s3'),
        ('generic', 'keyestudio_esp32_s3_pro'),
    ]
    # Profile changes may reuse objects but never another build mode.
    for records in paths.values():
        assert [(display, board) for display, board, unused in records] == expected
        assert [entry['already_built'] for unused, unused2, entry in records] == [
            False, not clean, not clean, not clean, not clean, not clean
        ]


# Configure isolated CMake trees to inspect the exact chosen source list.
def check_component_choices(working: Path) -> None:
    """Check CMake includes only the display and radio sources requested."""
    mock = working / 'cmake-options'
    mock.mkdir()
    (mock / 'dummy.c').write_text('int kct_dummy(void) { return 0; }\n')
    cmake_project = r"""cmake_minimum_required(VERSION 3.22)
project(kct_component_check C)
function(idf_component_register)
    cmake_parse_arguments(KCT "" "" "SRCS;INCLUDE_DIRS;REQUIRES;PRIV_REQUIRES"
        ${ARGN})
    file(WRITE "${CMAKE_BINARY_DIR}/sources.txt"
        "${KCT_SRCS}\n${KCT_PRIV_REQUIRES}")
    add_library(kct_mock_component STATIC "${CMAKE_SOURCE_DIR}/dummy.c")
    set(COMPONENT_LIB kct_mock_component PARENT_SCOPE)
endfunction()
include("%s")
"""
    for name, component in [
        ('display', 'kct_display_controllers'),
        ('wireless', 'kct_esp_microcontrollers'),
        ('lvgl', 'kct_lvgl_system'),
    ]:
        target = ROOT / 'components' / component / 'CMakeLists.txt'
        (mock / 'CMakeLists.txt').write_text(cmake_project % target)
        choices = [
            ('all', ['-DKCT_DISPLAY_BACKENDS=all',
                     '-DCONFIG_SOC_LCD_RGB_SUPPORTED=ON'],
                'kct_display_controllers_qspi.c',
                'kct_display_controllers_st7701s.c'),
            ('qspi', ['-DKCT_DISPLAY_BACKENDS=qspi'],
                'kct_display_controllers_qspi.c',
                'kct_display_controllers_rgb_disabled.c'),
            ('rgb', ['-DKCT_DISPLAY_BACKENDS=rgb',
                     '-DCONFIG_SOC_LCDCAM_RGB_LCD_SUPPORTED=ON'],
                'kct_display_controllers_qspi_disabled.c',
                'kct_display_controllers_st7701s.c'),
            ('no_rgb_hardware', ['-DKCT_DISPLAY_BACKENDS=all'],
                'kct_display_controllers_qspi.c',
                'kct_display_controllers_rgb_disabled.c'),
        ] if name == 'display' else [
            ('with_radio', ['-DKCT_ENABLE_WIRELESS_CHECKS=ON',
                            '-DCONFIG_ESP_WIFI_ENABLED=ON',
                            '-DCONFIG_SOC_WIFI_SUPPORTED=ON'],
                'kct_esp_microcontrollers_wireless.c', 'esp_wifi'),
            ('no_radio', ['-DKCT_ENABLE_WIRELESS_CHECKS=OFF'],
                'kct_esp_microcontrollers_wireless_disabled.c',
                'kct_esp_microcontrollers_performance_counter_disabled.c'),
            ('profiling', ['-DKCT_ENABLE_WIRELESS_CHECKS=OFF',
                           '-DKCT_ENABLE_EXECUTION_PROFILING=ON'],
                'kct_esp_microcontrollers_performance_counter.c',
                'kct_esp_microcontrollers_wireless_disabled.c'),
        ] if name == 'wireless' else [
            ('sync', ['-DKCT_LVGL_ASYNC_FLUSH=OFF'],
                'kct_lvgl_system_flush_sync.c', ''),
            ('async', ['-DKCT_LVGL_ASYNC_FLUSH=ON'],
                'kct_lvgl_system_flush_async.c', ''),
        ]
        for choice, args, first, second in choices:
            folder = mock / (name + '_' + choice)
            result = subprocess.run(
                ['cmake', '-S', str(mock), '-B', str(folder)] + args,
                capture_output=True, text=True, check=False,
            )
            assert result.returncode == 0, result.stdout + result.stderr
            sources = (folder / 'sources.txt').read_text()
            assert first in sources, (choice, sources)
            if second:
                assert second in sources, (choice, sources)
            if choice == 'with_radio':
                assert 'kct_esp_microcontrollers_esp_now.c' in sources
                assert 'kct_esp_microcontrollers_esp_now_status.c' in sources
                assert 'kct_esp_microcontrollers_esp_now_unavailable.c' not in sources
            if choice == 'no_radio':
                assert 'esp_wifi' not in sources, sources
                assert 'kct_esp_microcontrollers_esp_now.c' not in sources
                assert 'kct_esp_microcontrollers_esp_now_status.c' in sources
            if choice == 'sync':
                assert 'kct_lvgl_system_flush_async.c' not in sources
            if choice == 'async':
                assert 'kct_lvgl_system_flush_sync.c' not in sources
            if choice == 'profiling':
                assert 'kct_esp_microcontrollers_performance_counter_disabled.c' not in sources
            if choice in ('qspi', 'no_rgb_hardware'):
                assert 'kct_display_controllers_st7701s.c' not in sources
        if name == 'display':
            invalid = subprocess.run(
                ['cmake', '-S', str(mock), '-B', str(mock / 'invalid'),
                 '-DKCT_DISPLAY_BACKENDS=unknown'],
                capture_output=True, text=True, check=False,
            )
            assert invalid.returncode != 0
            assert 'Unknown KCT_DISPLAY_BACKENDS' in invalid.stderr


def main() -> None:
    with tempfile.TemporaryDirectory(prefix='kct-build-speed-') as temporary:
        working = Path(temporary)
        tools = working / 'tools'
        tools.mkdir()
        idf = tools / 'idf.py'
        idf.write_text(MOCK_IDF)
        idf.chmod(0o755)
        ccache = tools / 'ccache'
        ccache.write_text('#!/bin/sh\nexit 0\n')
        ccache.chmod(0o755)

        script = ROOT / 'framework_tests/build_all_configurations.zsh'
        log = working / 'incremental.log'
        cache = working / 'matrix-cache'
        entries = run_script(script, tools, log, {
            'KCT_MATRIX_BUILD_ROOT': str(cache),
            'KCT_MATRIX_CLEAN_EACH': '0',
        })
        check_matrix(entries, clean=False)

        # Repeat the matrix with the same output directory. All previous
        # project/mode combinations should already have compiled outputs.
        log = working / 'second-run.log'
        entries = run_script(script, tools, log, {
            'KCT_MATRIX_BUILD_ROOT': str(cache),
            'KCT_MATRIX_CLEAN_EACH': '0',
        })
        assert len(entries) == 120
        assert all(entry['already_built'] for entry in entries)

        log = working / 'clean.log'
        entries = run_script(script, tools, log, {
            'KCT_MATRIX_BUILD_ROOT': str(cache),
            'KCT_MATRIX_CLEAN_EACH': '1',
        })
        check_matrix(entries, clean=True)

        # The smaller CI matrix must call build just once for each mode,
        # without invoking set-target and resetting the build output.
        log = working / 'target.log'
        target = ROOT / 'framework_tests/ci/target_build_matrix.zsh'
        entries = run_script(target, tools, log, {
            'KCT_BUILD_TEST_NO_WRITE': '1',
        })
        assert len(entries) == 40
        assert sum('build' in entry['args'] for entry in entries) == 20
        assert sum('size-components' in entry['args'] for entry in entries) == 20
        assert all('set-target' not in entry['args'] for entry in entries)
        assert all('-DIDF_TARGET=esp32s3' in entry['args']
                   for entry in entries if 'build' in entry['args'])

        check_component_choices(working)

    print('PASS: build reuse, clean mode and optional component choices')


if __name__ == '__main__':
    main()

# End of file.
