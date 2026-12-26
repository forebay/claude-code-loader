#ifndef SETTINGS_FILE_H
#define SETTINGS_FILE_H

#include <stddef.h>
#include <stdint.h>

#include "cJSON.h"

typedef enum settings_file_state {
    SETTINGS_FILE_READ,
    SETTINGS_FILE_INVALID,
    SETTINGS_FILE_UNREADABLE,
    SETTINGS_FILE_OUT_OF_MEMORY
} settings_file_state;

/**
 * What a settings file of Claude Code's holds, freed by the caller; NULL with SETTINGS_FILE_READ for one that is not there
 * or has nothing in it, with SETTINGS_FILE_INVALID for one that is no JSON, and with SETTINGS_FILE_UNREADABLE for
 * one that is there and whose bytes cannot be read.
 *
 * @implNote Claude Code reads a file with a byte order mark, and one in UTF-16 with its mark too, which is what `>` writes
 * in the PowerShell Windows comes with, so what such a file says counts. It also reads a zero character and a nesting
 * deeper than CJSON_NESTING_LIMIT, which this does not and calls no JSON.
 */
cJSON *read_settings_file(const char *path, settings_file_state *state);

/** What the length bytes of text at bytes hold, as read_settings_file answers those of a file without a mark. */
cJSON *parse_settings_json(const uint8_t *bytes, size_t length, settings_file_state *state);

#endif
