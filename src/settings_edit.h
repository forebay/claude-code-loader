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

/** What text holds, NULL for no file or one with nothing in it; 0 as read_settings_text when it is no object of JSON. */
int parse_settings_text(const char *path, const settings_text *text, cJSON **settings, cJSON **refusal);

typedef enum settings_edit_outcome { SETTINGS_EDITED, SETTINGS_LEFT, SETTINGS_REFUSED } settings_edit_outcome;

/** Makes *edited of what the file holds now, or says to leave it as it is; REFUSED as read_settings_text. */
typedef settings_edit_outcome (*settings_edit)(const void *context, const settings_text *now, settings_text *edited,
                                               cJSON **refusal);

/**
 * Writes what edit makes of the file at path. A file another program changed while edit was at work is read again and
 * edit asked anew; REFUSED when that does not end or the file cannot be written. A change of theirs between the last look
 * at the file and its replacement, a moment later, is lost, since nothing here keeps another program from writing.
 */
settings_edit_outcome edit_settings(const char *path, settings_edit edit, const void *context, cJSON **refusal);

#endif
