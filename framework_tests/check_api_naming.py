#!/usr/bin/env python3
#
# File: framework_tests/check_api_naming.py
#
# Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
#
# License: GPL-3.0-or-later
#

"""Guard the reviewed API and helper names against regression."""

from pathlib import Path
import re
import sys

# Exact reviewed migrations, rather than imposing new rules on older APIs.
RENAMES = {
    "kct_display_controllers_rgb_framebuffer_acquire":
        "kct_display_controllers_rgb_acquire_framebuffer",
    "kct_display_controllers_rgb_framebuffer_flush":
        "kct_display_controllers_rgb_flush_framebuffer",
    "kct_display_controllers_rgb_framebuffer_release":
        "kct_display_controllers_rgb_release_framebuffer",
    "kct_display_write_command_locked":
        "kct_display_controllers_write_command_locked",
    "kct_display_set_window_locked":
        "kct_display_controllers_set_address_window_locked",
    "kct_lvgl_flush_worker":
        "kct_lvgl_system_flush_worker",
    "kct_lvgl_flush_wait":
        "kct_lvgl_system_wait_for_flush",
    "kct_lvgl_start_worker":
        "kct_lvgl_system_start_flush_worker",
    "kct_lvgl_stop_worker":
        "kct_lvgl_system_stop_flush_worker",
    "kct_motion_control_initialize_with_capacity":
        "kct_motion_control_initialize_with_queue_capacity",
    "kct_performance_counter_record":
        "kct_esp_microcontrollers_record_performance_counter",
    "kct_performance_counter":
        "kct_esp_microcontrollers_performance_counter",
    "KCT_PERFORMANCE_BEGIN":
        "kct_esp_microcontrollers_begin_performance_counter",
    "KCT_PERFORMANCE_END":
        "kct_esp_microcontrollers_end_performance_counter",
}


def main() -> int:
    root = Path(__file__).resolve().parent.parent
    paths = [p for folder in ("components", "userland_test_applications",
                              "framework_tests/host_mock", "documentation")
             for p in (root / folder).rglob("*")
             if p.is_file() and p.suffix in (".c", ".h", ".md", ".cmake")]
    pattern = re.compile(r"\b(?:" + "|".join(map(re.escape, RENAMES)) + r")\b")
    seen = set()
    failures = []
    for path in paths:
        # The migration table intentionally shows the removed spellings.
        if path == root / "documentation/technical/kct_api_naming_2026_12_1_0.md":
            continue
        source = path.read_text(encoding="utf-8")
        for number, line in enumerate(source.splitlines(), 1):
            for match in pattern.finditer(line):
                failures.append(f"{path.relative_to(root)}:{number}: "
                                f"use {RENAMES[match.group()]} instead")
        if path.suffix in (".c", ".h") and path.is_relative_to(root / "components"):
            seen.update(re.findall(r"\b(?:kct_|KCT_)\w+\b", source))
    for name in RENAMES.values():
        if name not in seen:
            failures.append(f"Missing reviewed symbol: {name}")
    include = root / "components/kct_esp_microcontrollers/include"
    if (include / "kct_performance_counter.h").exists():
        failures.append("Obsolete performance counter header still exists")
    if not (include / "kct_esp_microcontrollers_performance_counter.h").is_file():
        failures.append("Missing component-prefixed performance counter header")
    if failures:
        print("\n".join(failures), file=sys.stderr)
        return 1
    print("PASS: reviewed API and private helper naming")
    return 0


if __name__ == "__main__":
    sys.exit(main())

# End of file.
