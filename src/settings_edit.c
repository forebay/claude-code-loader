#include "settings_edit.h"

#include <string.h>

#include "cli/refusal.h"
#include "settings_file.h"
#include "spisor/allocation.h"
#include "spisor/file.h"

#define MOST_TRIES 10

static int refuse(const char *path, const char *what, const char *fix, cJSON **refusal) {
    const char *message[2] = {path, what};
    *refusal = cli_refusal(message, 2, fix);
    return 0;
}

int read_settings_text(const char *path, settings_text *text, cJSON **refusal) {
    spisor_read_outcome outcome;
    text->length = 0;
    text->bytes = (char *)spisor_read_file_reporting(path, &text->length, &outcome);
    if (outcome != SPISOR_READ_FAILED) {
        return outcome == SPISOR_READ_DONE;
    }
    spisor_file_presence presence = spisor_probe_file(path);
    if (presence == SPISOR_FILE_MISSING || presence == SPISOR_FILE_OUT_OF_MEMORY) {
        return presence == SPISOR_FILE_MISSING;
    }
    return refuse(path, " cannot be read", "close what holds it, or see to it that you may read it", refusal);
}

int parse_settings_text(const char *path, const settings_text *text, cJSON **settings, cJSON **refusal) {
    *settings = NULL;
    if (text->bytes == NULL) {
        return 1;
    }
    settings_file_state state;
    *settings = parse_settings_bytes((const uint8_t *)text->bytes, text->length, &state);
    if (state == SETTINGS_FILE_OUT_OF_MEMORY) {
        return 0;
    }
    if (state == SETTINGS_FILE_READ && (*settings == NULL || cJSON_IsObject(*settings))) {
        return 1;
    }
    cJSON_Delete(*settings);
    *settings = NULL;
    return refuse(path, " holds no JSON object, so nothing in it was changed", "mend it in an editor", refusal);
}

static int is_same_text(const settings_text *left, const settings_text *right) {
    if (left->bytes == NULL || right->bytes == NULL) {
        return left->bytes == right->bytes;
    }
    return left->length == right->length && memcmp(left->bytes, right->bytes, left->length) == 0;
}

/** Writes edited if the file still holds before: EDITED, REFUSED, or LEFT when it holds something else now. */
static settings_edit_outcome write_over(const char *path, const settings_text *before, const settings_text *edited,
                                        cJSON **refusal) {
    settings_text now;
    if (!read_settings_text(path, &now, refusal)) {
        return SETTINGS_REFUSED;
    }
    int is_same = is_same_text(before, &now);
    spisor_memory_release(now.bytes);
    if (!is_same) {
        return SETTINGS_LEFT;
    }
    spisor_status written = spisor_replace_file(path, (const uint8_t *)edited->bytes, edited->length);
    if (written == SPISOR_REFUSED) {
        refuse(path, " cannot be written", "close what holds it, or see to it that you may write it", refusal);
    }
    return written == SPISOR_OK ? SETTINGS_EDITED : SETTINGS_REFUSED;
}

settings_edit_outcome edit_settings(const char *path, settings_edit edit, const void *context, cJSON **refusal) {
    for (int tried = 0; tried < MOST_TRIES; tried++) {
        settings_text now;
        settings_text edited = {NULL, 0};
        if (!read_settings_text(path, &now, refusal)) {
            return SETTINGS_REFUSED;
        }
        settings_edit_outcome made = edit(context, &now, &edited, refusal);
        settings_edit_outcome written = made == SETTINGS_EDITED ? write_over(path, &now, &edited, refusal) : made;
        spisor_memory_release(edited.bytes);
        spisor_memory_release(now.bytes);
        if (made != SETTINGS_EDITED || written != SETTINGS_LEFT) {
            return written;
        }
    }
    refuse(path, " is changed by another program all the time", "close it, then try again", refusal);
    return SETTINGS_REFUSED;
}
