#!/usr/bin/env python3
#
# File: framework_tests/check_line_width.py
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
#

# Check the framework's 80-character source and documentation convention.
# Markdown tables are exempt because column alignment improves readability.

from pathlib import Path
import sys


# Guard review-friendly line lengths in C, headers and Markdown. This check is
# intentionally separate from semantic compiler checks.
# A non-zero exit makes oversized lines a release-check failure.
def main() -> int:
    root = Path(__file__).resolve().parent.parent
    failures = []

    for path in sorted(root.rglob("*")):
        if not path.is_file() or path.suffix not in (".c", ".h", ".md"):
            continue

        for number, line in enumerate(path.read_text().splitlines(), 1):
            if path.suffix == ".md" and line.lstrip().startswith("|"):
                continue
            # Preserve the user's standard developer attribution line,
            # which is 82 characters and deliberately left unchanged.
            if line.strip() == (
                "/// Developer: Philip Wyett "
                "<development.group@kathenas.org>, All rights reserved."
            ):
                continue

            if len(line) > 80:
                failures.append(
                    f"{path.relative_to(root)}:{number}: "
                    f"{len(line)} characters (maximum 80)"
                )

    if failures:
        print("Source line-width check failed:", file=sys.stderr)
        for failure in failures:
            print(failure, file=sys.stderr)
        return 1

    print("PASS: C, header and Markdown lines are within 80 characters")
    return 0


if __name__ == "__main__":
    sys.exit(main())

# End of file.
