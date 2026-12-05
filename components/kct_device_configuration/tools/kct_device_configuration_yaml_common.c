///
/// @file kct_device_configuration_yaml_common.c
///
/// @brief Implements common YAML reading, scalar parsing and C output.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <ctype.h>
#include <errno.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

#include "kct_device_configuration_yaml_common.h"

/// @brief Test a YAML character for whitespace without integer casts.
/// @details The ctype functions require an unsigned character value or EOF.
/// @param character Character from the input scalar.
/// @return true when the character is whitespace.
static bool kct_device_configuration_yaml_is_space(char character)
{
    const uint8_t character_byte = character;

    return isspace(character_byte) != 0;
}

/// @brief Trim whitespace directly in a mutable scalar buffer.
/// @details Advance past leading space and replace trailing whitespace with a
/// terminator, without allocating memory.
/// @param text Input buffer containing NUL-terminated text.
/// @return A pointer into the original buffer.
char *kct_device_configuration_yaml_trim_whitespace(char *text)
{
    while(kct_device_configuration_yaml_is_space(*text)) {
        text++;
    }

    char *end = text + strlen(text);
    while(end > text && kct_device_configuration_yaml_is_space(end[-1])) {
        end--;
    }
    *end = '\0';

    return text;
}

/// @brief Discard YAML comments outside quoted scalar values.
/// @details A hash starts a comment only at the beginning or after whitespace,
/// and only when outside either type of quote. This is a limited YAML subset;
/// escapes and unmatched quotes are explicitly rejected.
/// @param text Writable input line to shorten in place.
static bool kct_device_configuration_yaml_remove_comment(char *text)
{
    bool in_single_quote = false;
    bool in_double_quote = false;

    for(size_t index = 0u; text[index] != '\0'; index++) {
        if(text[index] == '\\') {
            // Backslash escapes are intentionally outside the supported
            // profile grammar, including inside quoted strings.
            return false;
        }

        if(text[index] == '\'' && !in_double_quote) {
            // Doubled single quotes are not interpreted as YAML escapes.
            if(in_single_quote && text[index + 1u] == '\'') {
                return false;
            }
            in_single_quote = !in_single_quote;
        } else if(text[index] == '"' && !in_single_quote) {
            in_double_quote = !in_double_quote;
        } else if(text[index] == '#' && !in_single_quote && !in_double_quote &&
            (index == 0u ||
                kct_device_configuration_yaml_is_space(text[index - 1u]))) {
            text[index] = '\0';
            break;
        }
    }

    return !in_single_quote && !in_double_quote;
}

/// @brief Prepare the state used for reading a YAML profile.
/// @details Validate the requested section capacity, clear the reader and open
/// the file for textual input. File errors are reported with the path.
/// @param reader Storage for the reader state.
/// @param path Input path.
/// @param maximum_section_length Allowed top-level section name length.
/// @return true when the file opens successfully.
bool kct_device_configuration_yaml_open(
    kct_device_configuration_yaml_reader *reader, const char *path,
    size_t maximum_section_length)
{
    if(reader == NULL || path == NULL || maximum_section_length == 0u ||
       maximum_section_length > sizeof(reader->section)) {
        return false;
    }

    *reader = (kct_device_configuration_yaml_reader){0};
    reader->input = fopen(path, "r");
    reader->path = path;
    reader->maximum_section_length = maximum_section_length;
    reader->valid = reader->input != NULL;

    if(!reader->valid) {
        fprintf(stderr, "Could not open YAML configuration '%s'\n", path);
    }

    return reader->valid;
}

/// @brief Read one mapping entry from the supported YAML subset.
/// @details Maintain line numbers and a current section; skip empty lines,
/// reject overlong or malformed entries and return borrowed slices of the
/// line buffer.
/// @param reader Open, valid YAML reader.
/// @param entry Receives pointers to the current section, key and value.
/// @return true when an entry is available; false on end of file or error.
bool kct_device_configuration_yaml_next(
    kct_device_configuration_yaml_reader *reader,
    kct_device_configuration_yaml_entry *entry)
{
    if(reader == NULL || entry == NULL || reader->input == NULL ||
        !reader->valid) {
        return false;
    }

    while(fgets(reader->line, sizeof(reader->line), reader->input) != NULL) {
        reader->line_number++;
        // Reject truncated lines rather than silently treating a partial
        // mapping as a complete field.
        if(strchr(reader->line, '\n') == NULL && !feof(reader->input)) {
            fprintf(stderr, "%s:%u: line is too long\n", reader->path,
                reader->line_number);
            reader->valid = false;
            return false;
        }

        if(!kct_device_configuration_yaml_remove_comment(reader->line)) {
            fprintf(stderr, "%s:%u: unsupported YAML quoting or escape\n",
                reader->path, reader->line_number);
            reader->valid = false;
            return false;
        }

        size_t indentation = 0u;
        while(reader->line[indentation] == ' ' || reader->line[indentation] ==
            '\t') {
            indentation++;
        }

        if(strchr(reader->line, '\t') != NULL) {
            fprintf(stderr, "%s:%u: YAML tabs are not supported\n",
                reader->path, reader->line_number);
            reader->valid = false;
            return false;
        }

        char *text =
            kct_device_configuration_yaml_trim_whitespace(reader->line);
        if(*text == '\0') {
            continue;
        }

        char *colon = strchr(text, ':');
        if(colon == NULL) {
            fprintf(stderr, "%s:%u: expected a YAML mapping entry\n",
                reader->path, reader->line_number);
            reader->valid = false;
            return false;
        }
        *colon = '\0';

        char *key = kct_device_configuration_yaml_trim_whitespace(text);
        char *value = kct_device_configuration_yaml_trim_whitespace(colon + 1);
        // A key without a value starts a new top-level mapping section.
        if(*value == '\0') {
            if(indentation != 0u || strlen(key) >=
                reader->maximum_section_length) {
                fprintf(stderr, "%s:%u: invalid YAML section\n",
                    reader->path, reader->line_number);
                reader->valid = false;
                return false;
            }

            if(strlen(key) >=
                KCT_DEVICE_CONFIGURATION_YAML_SECTION_NAME_CAPACITY ||
                reader->section_count >=
                    KCT_DEVICE_CONFIGURATION_YAML_SECTION_COUNT) {
                fprintf(stderr, "%s:%u: too many or overlong sections\n",
                    reader->path, reader->line_number);
                reader->valid = false;
                return false;
            }

            for(size_t index = 0u; index < reader->section_count;
                index++) {
                if(strcmp(reader->section_names[index], key) == 0) {
                    fprintf(stderr, "%s:%u: duplicate YAML section '%s'\n",
                        reader->path, reader->line_number, key);
                    reader->valid = false;
                    return false;
                }
            }

            strcpy(reader->section_names[reader->section_count], key);
            reader->section_count++;
            strcpy(reader->section, key);
            continue;
        }

        if(indentation == 0u || reader->section[0] == '\0') {
            fprintf(stderr, "%s:%u: invalid configuration entry\n",
                reader->path, reader->line_number);
            reader->valid = false;
            return false;
        }

        // Strings are slices of reader-owned memory and are overwritten
        // when the next input line is read.
        *entry = (kct_device_configuration_yaml_entry){
            .section = reader->section,
            .key = key,
            .value = value
        };

        return true;
    }

    return false;
}

/// @brief Mark a schema-rejected entry as an error.
/// @details Print the source line once and set the reader invalid so close
/// propagates failure.
/// @param reader Reader whose latest field was rejected.
void
    kct_device_configuration_yaml_invalid_entry(
        kct_device_configuration_yaml_reader *reader)
{
    if(reader != NULL && reader->valid) {
        fprintf(stderr, "%s:%u: invalid configuration entry\n",
            reader->path, reader->line_number);
        reader->valid = false;
    }
}

/// @brief Finish the input file and report whether it parsed cleanly.
/// @details A prior schema or syntax error, read failure or close failure
/// causes a false result.
/// @param reader Open reader to close.
/// @return true if all input processing succeeded.
bool kct_device_configuration_yaml_close(kct_device_configuration_yaml_reader
    *reader)
{
    if(reader == NULL || reader->input == NULL) {
        return false;
    }

    if(ferror(reader->input) != 0) {
        fprintf(stderr, "I/O error reading '%s'\n", reader->path);
        reader->valid = false;
    }

    if(fclose(reader->input) != 0) {
        reader->valid = false;
    }
    reader->input = NULL;

    return reader->valid;
}

/// @brief Copy a scalar while applying supported YAML quoting rules.
/// @details Trim surrounding whitespace, remove matching quote delimiters if
/// present, reject truncation and terminate the destination string.
/// @param destination Output character buffer.
/// @param capacity Capacity of that buffer.
/// @param value Source scalar.
/// @return true when the complete value fits.
bool kct_device_configuration_yaml_copy_scalar(
    char *destination, size_t capacity, const char *value)
{
    if(destination == NULL || value == NULL || capacity == 0u) {
        return false;
    }

    while(kct_device_configuration_yaml_is_space(*value)) {
        value++;
    }

    size_t length = strlen(value);
    while(length > 0u && kct_device_configuration_yaml_is_space(value[length -
        1u])) {
        length--;
    }

    // The accepted scalar subset permits only matching outer quote marks.
    // Escaped characters and nested quote delimiters are rejected.
    for(size_t index = 0u; index < length; index++) {
        if(value[index] == '\\') {
            return false;
        }
    }
    if(length >= 2u && (value[0] == '"' || value[0] == '\'')) {
        const char quote = value[0];
        if(value[length - 1u] != quote) {
            return false;
        }
        value++;
        length -= 2u;
    }

    for(size_t index = 0u; index < length; index++) {
        if(value[index] == '\'' || value[index] == '"') {
            return false;
        }
    }

    if(length >= capacity) {
        return false;
    }

    memcpy(destination, value, length);
    destination[length] = '\0';

    return true;
}

/// @brief Read a whole decimal integer with range checking.
/// @details Inspect strtol errors and reject trailing non-whitespace content
/// without modifying the input string.
/// @param value Source number text.
/// @param result Receives the parsed number.
/// @param minimum Inclusive minimum.
/// @param maximum Inclusive maximum.
/// @return true if the input is a complete in-range decimal integer.
bool kct_device_configuration_yaml_parse_integer(
    const char *value, int *result, long minimum, long maximum)
{
    if(value == NULL || result == NULL || minimum > maximum) {
        return false;
    }

    // strtol reports overflow through errno; the end pointer detects
    // empty input and trailing non-numeric content.
    errno = 0;
    char *end = NULL;
    const long parsed_value = strtol(value, &end, 10);
    if(errno != 0 || end == value ||
       parsed_value < minimum || parsed_value > maximum) {
        return false;
    }

    // Do not modify the caller's string; it may live in read-only storage.
    while(kct_device_configuration_yaml_is_space(*end)) {
        end++;
    }

    if(*end != '\0') {
        return false;
    }

    *result = parsed_value;

    return true;
}

/// @brief Read a fixed-length bracketed list of integer values.
/// @details Use a local copy for tokenisation; require a closing bracket, an
/// exact element count and values within the supplied range.
/// @param value Source list text.
/// @param result Integer output array.
/// @param expected_count Exact number of elements expected.
/// @param minimum Inclusive minimum.
/// @param maximum Inclusive maximum.
/// @return true if every list element is valid.
bool kct_device_configuration_yaml_parse_integer_list(
    const char *value, int *result, size_t expected_count,
    long minimum, long maximum)
{
    if(value == NULL || result == NULL || strlen(value) >=
        KCT_DEVICE_CONFIGURATION_YAML_LINE_CAPACITY) {
        return false;
    }

    // Split the local copy on commas; caller-supplied YAML is not modified.
    char buffer[KCT_DEVICE_CONFIGURATION_YAML_LINE_CAPACITY];
    strcpy(buffer, value);
    char *cursor = kct_device_configuration_yaml_trim_whitespace(buffer);
    if(*cursor != '[') {
        return false;
    }

    char *close_bracket = strrchr(cursor, ']');
    if(close_bracket == NULL ||
       *kct_device_configuration_yaml_trim_whitespace(close_bracket + 1) !=
           '\0') {
        return false;
    }
    *close_bracket = '\0';
    cursor++;

    size_t count = 0u;
    while(*kct_device_configuration_yaml_trim_whitespace(cursor) != '\0') {
        char *comma = strchr(cursor, ',');
        if(comma != NULL) {
            *comma = '\0';
        }

        char *element = kct_device_configuration_yaml_trim_whitespace(cursor);
        if(count >= expected_count ||
           !kct_device_configuration_yaml_parse_integer(element,
               &result[count], minimum, maximum)) {
            return false;
        }

        count++;
        if(comma == NULL) {
            break;
        }

        cursor = comma + 1;
    }

    return count == expected_count;
}

/// @brief Write a safely escaped quoted C literal.
/// @details Escape embedded quotes and backslashes; reject newline and
/// carriage-return characters and propagate output errors.
/// @param output Open generated source file.
/// @param value Text to encode.
/// @return true on success.
bool kct_device_configuration_yaml_emit_c_string(FILE *output,
    const char *value)
{
    if(output == NULL || value == NULL || fputc('"', output) == EOF) {
        return false;
    }

    const char *character = value;
    size_t emitted_characters = 0u;

    while(*character != '\0') {
        const uint8_t character_byte = *character;

        // Adjacent C literals retain the exact same string value.
        // Only split at ASCII characters to preserve UTF-8 sequences.
        if(emitted_characters >= 56u && character_byte < 128u) {
            if(fputs("\"\n        \"", output) == EOF) {
                return false;
            }

            emitted_characters = 0u;
        }

        if(character_byte == '"' || *character == '\\') {
            if(fputc('\\', output) == EOF) {
                return false;
            }
        }

        if(character_byte == '\n' || character_byte == '\r' ||
            fputc(character_byte, output) == EOF) {
            return false;
        }

        emitted_characters++;
        character++;
    }

    return fputc('"', output) != EOF;
}

/// @brief Shared, safe finish for both YAML configuration generators.
bool kct_device_configuration_yaml_finish_output(
    FILE *output, const char *path, bool success)
{
    if(output == NULL || path == NULL) {
        return false;
    }

    if(fclose(output) != 0) {
        success = false;
    }

    if(!success) {
        remove(path);
        fprintf(stderr, "Failed while writing generated C source '%s'\n", path);
    }

    return success;
}

// End of file.
