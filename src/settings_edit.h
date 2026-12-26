#ifndef SETTINGS_EDIT_H
#define SETTINGS_EDIT_H

#include <stddef.h>

#include "cJSON.h"

/** The bytes of a settings file, NUL-terminated and freed; `bytes` is NULL for a file that is not there. */
typedef struct settings_text {
    char *bytes;
    size_t length;
} settings_text;

/** Reads the file at path; 0 with *refusal set when it cannot be read, or with it NULL when memory runs out. */
int read_settings_text(const char *path, settings_text *text, cJSON **refusal);

/** What text holds, NULL for no file; 0 as read_settings_text when it is no object of JSON. */
int parse_settings_text(const char *path, const settings_text *text, cJSON **settings, cJSON **refusal);

/** How many bytes stand before the JSON in text: a byte order mark, which Claude Code takes and JSON itself does not. */
size_t settings_mark_length(const settings_text *text);

typedef enum settings_edit_outcome { SETTINGS_EDITED, SETTINGS_LEFT, SETTINGS_REFUSED } settings_edit_outcome;

/** Makes *edited of what the file holds now, or says to leave it as it is; REFUSED as read_settings_text. */
typedef settings_edit_outcome (*settings_edit)(const void *context, const settings_text *now, settings_text *edited,
                                               cJSON **refusal);

/**
 * Writes what edit makes of the file at path. A file another program changed while edit was at work is read again and
 * edit asked anew, so no change of theirs is lost; REFUSED when that does not end or the file cannot be written.
 */
settings_edit_outcome edit_settings(const char *path, settings_edit edit, const void *context, cJSON **refusal);

#endif
