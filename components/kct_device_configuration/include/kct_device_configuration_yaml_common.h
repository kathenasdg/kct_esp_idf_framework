///
/// @file kct_device_configuration_yaml_common.h
///
/// @brief Shared host-side YAML subset reader, field parsing and C output.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

enum {
    KCT_DEVICE_CONFIGURATION_YAML_LINE_CAPACITY = 1024,
    KCT_DEVICE_CONFIGURATION_YAML_SECTION_CAPACITY = 512,
    KCT_DEVICE_CONFIGURATION_YAML_SECTION_NAME_CAPACITY = 64,
    KCT_DEVICE_CONFIGURATION_YAML_SECTION_COUNT = 16
};

/// @brief A parsed mapping entry; strings remain valid until the next read.
typedef struct {
    /// @brief Current top-level section, borrowed from the reader.
    const char *section;
    const char *key; ///< Current key name, borrowed from the line buffer.
    /// @brief Current scalar or list text, borrowed from the line buffer.
    const char *value;
} kct_device_configuration_yaml_entry;

/// @brief Tracks a single YAML file and its current section and line.
typedef struct {
    FILE *input; ///< Open input stream; NULL after close.
    const char *path; ///< Diagnostic filename; caller owns the string.
    /// @brief Reusable buffer for one source line.
    char line[KCT_DEVICE_CONFIGURATION_YAML_LINE_CAPACITY];
    /// @brief Reader-owned name of the current top-level section.
    char section[KCT_DEVICE_CONFIGURATION_YAML_SECTION_CAPACITY];
    /// @brief Names of previously seen sections for duplicate detection.
    char section_names[KCT_DEVICE_CONFIGURATION_YAML_SECTION_COUNT]
        [KCT_DEVICE_CONFIGURATION_YAML_SECTION_NAME_CAPACITY];
    size_t section_count; ///< Number of top-level sections seen.
    size_t maximum_section_length; ///< Maximum permitted section name length.
    unsigned int line_number; ///< One-based source line number for diagnostics.
    bool valid; ///< Set false if parsing or file operations fail.
} kct_device_configuration_yaml_reader;

/// @brief Initialise a reader for the supported YAML mapping subset.
/// @details The reader owns the opened FILE stream and a line/section buffer;
/// it is not a general-purpose YAML parser.
/// @param reader Reader state to initialise.
/// @param path Path to the YAML file.
/// @param maximum_section_length Maximum accepted top-level section name
/// length.
/// @return true if the inputs and file opening are valid.
bool kct_device_configuration_yaml_open(
    kct_device_configuration_yaml_reader *reader, const char *path,
    size_t maximum_section_length);

/// @brief Read the next section-qualified YAML value.
/// @details Skip blank lines and comments, update the current top-level section
/// and return an entry for each indented key. Entry strings point into the
/// reusable reader buffer.
/// @param reader Open reader to advance.
/// @param entry Receives borrowed section, key and value pointers.
/// @return true on an entry; false at end of file or after a parsing error.
bool kct_device_configuration_yaml_next(
    kct_device_configuration_yaml_reader *reader,
    kct_device_configuration_yaml_entry *entry);

/// @brief Report an invalid field and invalidate its reader.
/// @details Use this after higher-level schema validation rejects a mapping
/// entry so the later close reports failure.
/// @param reader Reader containing the offending line.
void
    kct_device_configuration_yaml_invalid_entry(
        kct_device_configuration_yaml_reader *reader);

/// @brief Close the YAML input stream and report overall success.
/// @details Include prior parse errors and file I/O or close errors in the
/// final result. The stream pointer is cleared afterwards.
/// @param reader Previously opened reader.
/// @return true only if no read, validation or close error occurred.
bool kct_device_configuration_yaml_close(kct_device_configuration_yaml_reader
    *reader);

/// @brief Trim leading and trailing whitespace in a writable string.
/// @details Trailing spaces are replaced with a terminator. The returned
/// pointer may start within the original buffer.
/// @param value Mutable, NUL-terminated text buffer.
/// @return A pointer to the first non-space character in the same buffer.
char *kct_device_configuration_yaml_trim_whitespace(char *value);

/// @brief Copy a short YAML scalar into an owned destination buffer.
/// @details Remove surrounding whitespace and a matching pair of single or
/// double quotes. The original input is never modified.
/// @param destination Writable output buffer.
/// @param capacity Destination size including the terminator.
/// @param value Source YAML scalar.
/// @return true when the scalar fits and its optional quotes are balanced.
bool kct_device_configuration_yaml_copy_scalar(
    char *destination, size_t capacity, const char *value);

/// @brief Parse a base-ten integer within supplied inclusive limits.
/// @details Reject overflow, empty values, out-of-range numbers and trailing
/// non-whitespace text.
/// @param value Text containing an integer.
/// @param result Receives the validated value on success.
/// @param minimum Smallest permitted value.
/// @param maximum Largest permitted value.
/// @return true when a complete, in-range integer was parsed.
bool kct_device_configuration_yaml_parse_integer(
    const char *value, int *result, long minimum, long maximum);

/// @brief Parse a fixed-size bracketed list of decimal integers.
/// @details Require a closing bracket, no trailing text, the expected number of
/// elements and an in-range value for every element.
/// @param value YAML list text including square brackets.
/// @param result Output array for parsed integers.
/// @param count Exact required number of elements.
/// @param minimum Inclusive minimum for each entry.
/// @param maximum Inclusive maximum for each entry.
/// @return true only when every item is valid and the count is exact.
bool kct_device_configuration_yaml_parse_integer_list(
    const char *value, int *result, size_t count, long minimum, long maximum);

/// @brief Write a YAML value as a quoted C string literal.
/// @details Escape quote and backslash characters and reject embedded carriage
/// returns or newlines so the generated translation unit remains well formed.
/// @param output Open generated C file.
/// @param value NUL-terminated value to write.
/// @return true only if every output operation succeeded.
bool kct_device_configuration_yaml_emit_c_string(FILE *output,
    const char *value);

/// @brief Complete a generated C file and remove it if writing failed.
/// @details This keeps an incomplete file out of later firmware builds.
bool kct_device_configuration_yaml_finish_output(
    FILE *output, const char *path, bool success);

// End of file.
