<!--
File: readme.md

Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.

License: GPL-3.0-or-later
-->

# Framework tests

These checks help detect software regressions before a firmware build is
flashed to a board. They do not prove the wiring, power supply, motor safety
or timing of real hardware.

## Start here

- [Host regression guide](host_mock/host_mock_readme.md): build and run the
  deterministic C tests with Clang or GCC, without installing ESP-IDF.
- `check_file_style.py`: check file headers and end-of-file markers.
- `check_line_width.py`: check framework source and documentation width.
- `check_api_naming.py`: guard the reviewed API and helper names.
- `build_all_configurations.zsh`: build application/profile combinations
  using an installed ESP-IDF environment, in Debug and Release modes.
- `component_memory_usage.zsh`: collect linked component memory and flash
  reports from an ESP-IDF application build.
- `ci/target_build_matrix.zsh` and `ci/hardware_smoke_test.zsh`: target
  compilation and hardware checks where the necessary boards are available.

From the framework root, run `zsh framework_tests/host_mock/test_mock_run.zsh`
for the host suite, or read the host guide for compiler and sanitiser options.
These tests use simulated drivers and cannot substitute for real target builds.

<!-- End of file. -->
