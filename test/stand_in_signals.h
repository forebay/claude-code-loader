#ifndef STAND_IN_SIGNALS_H
#define STAND_IN_SIGNALS_H

#include <stdio.h>
#include <string.h>

#include "cJSON.h"
#include "pause.h"
#include "process_environment.h"
#include "spisor/file.h"
#include "spisor/json_file.h"

/** @file The folder a test and its stand-ins, for the layers and for Claude Code, tell each other through. */

#define SIGNALS_VARIABLE "FAKE_APPLICATION_SIGNALS"
#define SIGNAL_PATH_SIZE 1200
#define LONGEST_HOLD_MILLISECONDS 60000
#define HOLD_STEP_MILLISECONDS 20

typedef struct signal_path {
    char text[SIGNAL_PATH_SIZE];
} signal_path;

/** The file called name; one that is nowhere when the folder is not told. */
static inline signal_path signal_named(const char *name) {
    static cJSON *environment = NULL;
    environment = environment == NULL ? spisor_process_environment() : environment;
    const char *folder = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(environment, SIGNALS_VARIABLE));
    signal_path path;
    snprintf(path.text, sizeof path.text, "%s/%s", folder == NULL ? "no-signals" : folder, name);
    return path;
}

static inline int is_signalled(const char *name) {
    return spisor_probe_file(signal_named(name).text) == SPISOR_FILE_PRESENT;
}

static inline void signal_text(const char *name, const char *text) {
    (void)spisor_replace_file(signal_named(name).text, (const uint8_t *)text, strlen(text));
}

static inline cJSON *signalled_json(const char *name) {
    spisor_json_file_state state;
    return spisor_read_json_file(signal_named(name).text, &state);
}

/** Waits while name is there, saying in `<name>.reached` that it does; 0 when asks_to_stop, NULL for never, cut it short. */
static inline int hold_while_signalled(const char *name, int (*asks_to_stop)(void *context), void *context) {
    char reached[64];
    snprintf(reached, sizeof reached, "%s.reached", name);
    if (is_signalled(name)) {
        signal_text(reached, "");
    }
    for (int waited = 0; is_signalled(name) && waited < LONGEST_HOLD_MILLISECONDS; waited += HOLD_STEP_MILLISECONDS) {
        if (asks_to_stop != NULL && asks_to_stop(context)) {
            return 0;
        }
        runtime_pause_milliseconds(HOLD_STEP_MILLISECONDS);
    }
    return 1;
}

#endif
