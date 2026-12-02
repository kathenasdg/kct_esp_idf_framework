#!/usr/bin/env python3
#
# File: framework_tests/check_preprocessor_policy.py
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
#

"""Keep production C configuration in CMake, not preprocessor branches."""

from pathlib import Path
import re
import sys

root = Path(__file__).resolve().parent.parent
forbidden = re.compile(r"^\s*#\s*(define|undef|if|ifdef|ifndef|elif|else|endif)\b")
failures = []
for folder in ("components", "userland_test_applications"):
    for path in (root / folder).rglob("*"):
        if path.suffix not in (".c", ".h") or not path.is_file():
            continue
        if any(part in ("managed_components", "build") or
               part.startswith("build_") for part in path.relative_to(root).parts):
            continue
        for number, line in enumerate(path.read_text().splitlines(), 1):
            if forbidden.match(line):
                failures.append(f"{path.relative_to(root)}:{number}: {line}")
if failures:
    print("\n".join(failures), file=sys.stderr)
    sys.exit(1)
print("PASS: no production C macro definitions or conditional directives")

# End of file.
