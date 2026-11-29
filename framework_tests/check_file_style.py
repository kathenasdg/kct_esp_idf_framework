#!/usr/bin/env python3
#
# File: framework_tests/check_file_style.py
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
#

"""Check standard framework file headers and end-of-file markers.

Files whose syntax does not permit comments, generated dependency locks and the
verbatim GPL licence text are left unchanged and are explicitly exempt.
"""

from pathlib import Path
import sys


# Syntax-limited files have explicit exceptions rather than false failures.
EXEMPT_FILES = {
    ".vscode/settings.json",  # JSON cannot contain comments.
    "gpl_3.txt",  # The GPL requires verbatim preservation of this text.
    # A compiled-in WAV is binary data, not a source or documentation file.
    "userland_test_applications/display_and_audio_controller_test/"
    "main/test_chime.wav",
    "userland_test_applications/display_and_audio_controller_test/"
    "main/test_chime.mp3",
    "userland_test_applications/display_and_audio_controller_test/"
    "main/test_chime.ogg",
}


# Validate only file layout conventions: this checker does not parse C, run
# tests or alter files. Report every violation so release maintainers can fix it
# before packaging.
def file_kind(path: Path) -> str:
    if path.suffix in (".c", ".h"):
        return "doxygen"
    if path.suffix == ".md":
        return "markdown"
    if path.suffix == ".lock":
        return "generated"
    if path.name == "readme_build.txt":
        return "comments"
    if (path.name in ("CMakeLists.txt", ".clang-format", ".gitignore")
            or path.name.endswith("doxyfile")
            or path.suffix in (".zsh", ".py", ".cmake", ".defaults",
                               ".yaml", ".yml")):
        return "comments"
    return "unknown"


# One file produces a complete list of local violations; no file is edited.
def validate(path: Path, root: Path) -> list[str]:
    relative = path.relative_to(root).as_posix()
    if relative in EXEMPT_FILES or file_kind(path) == "generated":
        return []

    kind = file_kind(path)
    if kind == "unknown":
        return ["unrecognised file type; review its comment syntax"]

    lines = path.read_text(encoding="utf-8").splitlines()
    if not lines:
        return ["file is empty"]

    errors = []
    if kind == "doxygen":
        header = "\n".join(lines[:16])
        required = (
            f"/// @file {path.name}",
            "/// @brief ",
            "/// Developer: ",
            "/// License: ",
        )
        footer = "// End of file."
    elif kind == "markdown":
        header = "\n".join(lines[:9])
        required = (
            "<!--\nFile: " + relative,
            "Developer: ",
            "License: ",
            "-->",
        )
        footer = "<!-- End of file. -->"
    else:
        header = "\n".join(lines[:28])
        # A valid shebang must precede the comment-only metadata block.
        if path.suffix == ".zsh" and lines[0] != "#!/bin/zsh":
            errors.append("Zsh shebang must be the first line")
        if path.suffix == ".py" and lines[0] != "#!/usr/bin/env python3":
            errors.append("Python shebang must be the first line")
        file_marker = ("# File: CMakeLists.txt" if path.name == "CMakeLists.txt"
                       else "# File: " + relative)
        required = (file_marker, "# Developer: ", "# License: ")
        footer = "# End of file."

    for marker in required:
        if marker not in header:
            errors.append(f"missing header field: {marker}")
    if lines[-1] != footer:
        errors.append(f"expected last line: {footer}")
    return errors


def main() -> int:
    root = Path(__file__).resolve().parent.parent
    failures = []
    checked = 0
    exempted = 0

    for path in sorted(root.rglob("*")):
        if not path.is_file():
            continue
        relative = path.relative_to(root).as_posix()
        if relative in EXEMPT_FILES or file_kind(path) == "generated":
            exempted += 1
            continue
        checked += 1
        for message in validate(path, root):
            failures.append((relative, message))

    if failures:
        for filename, message in failures:
            print(f"FAIL: {filename}: {message}")
        print(f"FAIL: {len(failures)} style errors in {checked} checked files")
        return 1

    print(f"PASS: {checked} files have standard headers and end markers")
    print(f"INFO: {exempted} syntax-limited or generated files left intact")
    return 0


if __name__ == "__main__":
    sys.exit(main())

# End of file.
