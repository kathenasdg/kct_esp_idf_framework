///
/// @file test_yaml_subset.c
///
/// @brief Reject malformed inputs to the build-host YAML profile reader.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

// Write short temporary YAML fixtures to test the intentionally restricted
// profile syntax. Invalid documents must return errors rather than partial
// success.
// Each YAML fragment is written to a fresh temporary file and parsed by the
// real restricted reader. Valid record counts and malformed input rejection
// protect generated-profile parsing without accepting arbitrary YAML features.

#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "kct_device_configuration_yaml_common.h"

/// @brief Parse a generated short fixture and compare its validity.
/// @details Always close and delete the temporary fixture after examining every
/// parsed entry.
static void check_yaml(const char *document, bool valid, size_t entries)
{
    char path[] = "/tmp/kct-yaml-XXXXXX";
    int descriptor = mkstemp(path);
    assert(descriptor >= 0);

    FILE *file = fdopen(descriptor, "w");
    assert(file != NULL);
    assert(fputs(document, file) >= 0);
    assert(fclose(file) == 0);

    kct_device_configuration_yaml_reader reader = {0};
    assert(kct_device_configuration_yaml_open(&reader, path, 64u));

    kct_device_configuration_yaml_entry entry = {0};
    size_t count = 0u;

    while(kct_device_configuration_yaml_next(&reader, &entry)) {
        count++;
        assert(entry.section != NULL && entry.key != NULL);
        assert(entry.value != NULL);
    }

    assert(kct_device_configuration_yaml_close(&reader) == valid);
    assert(count == entries);
    assert(unlink(path) == 0);
}

/// @details Keep valid nested profile syntax distinct from duplicates, tabs and
/// malformed values.
int main(void)
{
    // The valid nested document provides a baseline;
    // malformed duplicates, tabs and quoting must be rejected.
    check_yaml("device:\n  name: Guition\ndisplay:\n  width: 480\n",
        true, 2u);
    // Duplicate mapping keys could silently override hardware pin choices.
    check_yaml("device:\n  name: demo\ndevice:\n  model: x\n",
        false, 1u);
    check_yaml("device:\n\tname: invalid\n", false, 0u);
    check_yaml("device:\n  name: \\\"bad\\\"\n", false, 0u);
    check_yaml("device:\n  name: 'unfinished\n", false, 0u);
    check_yaml("device:\n  name: x\n  bad no colon\n", false, 1u);

    puts("PASS: strict build-host YAML subset parser");
    return 0;
}

// End of file.
