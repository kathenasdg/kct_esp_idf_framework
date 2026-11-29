#!/bin/zsh
#
# File: framework_tests/run_host_sanitizers.zsh
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
# Run the host mock suite with address and undefined-behaviour sanitizers
# enabled. Sanitizers check host execution; they cannot validate peripheral
# electrical behaviour.
#

# Run portable host tests with AddressSanitizer and UndefinedBehaviourSanitizer.
# This does not verify FreeRTOS timing, real buses or physical safety interlocks.

# Fail the release check when any host sanitizer reports a problem.
set -eu

root_dir="${0:A:h:h}"

for compiler in gcc clang; do
    if command -v "$compiler" >/dev/null 2>&1; then
        printf 'Running sanitised host suite with %s\n' "$compiler"
        KCT_TEST_SANITIZE=1 CC="$compiler" \
            zsh "$root_dir/framework_tests/host_mock/test_mock_run.zsh"
    fi
done

# End of file.
