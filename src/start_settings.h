#ifndef START_SETTINGS_H
#define START_SETTINGS_H

#include "cJSON.h"

/** @file What Claude Code starts with, in the user's own settings.json. A project's settings may still say otherwise. */

typedef enum start_setting { START_MODEL, START_MODE } start_setting;

/**
 * {file, model, mode} of the user's settings: the path of the file, and what a session starts with, each null when it is not
 * set and Claude Code decides. The caller frees it; NULL with *refusal set when the file cannot be read, holds no JSON
 * object or has something else than text where one of them belongs, and with it NULL when memory runs out.
 */
cJSON *start_settings(const cJSON *environment, cJSON **refusal);

/**
 * Sets one of them to wanted, NULL to have Claude Code decide, where it still is seen, what the page showed for it, NULL
 * for unset: {isChanged, settings}, `settings` as start_settings answers it afterwards. Where it is something else by now
 * nothing is written and `isChanged` is false, so the page shows what is there and the user decides again. Every other
 * byte of the file stays, also what another program writes meanwhile, but for a change in the last moment before the file is
 * replaced, which is lost (settings_edit.h). NULL as start_settings, and when the file is written in UTF-16.
 */
cJSON *change_start_setting(const cJSON *environment, start_setting setting, const char *seen, const char *wanted,
                            cJSON **refusal);

/** One value a page offers: what stands in the file and what Claude Code calls it. */
typedef struct start_choice {
    const char *value;
    const char *label;
} start_choice;

#define START_MODE_COUNT 6
/** The modes Claude Code knows. The last asks for nothing at all, which a page says before it is chosen. */
extern const start_choice START_MODES[START_MODE_COUNT];

#define START_MODEL_COUNT 9
/** The names Claude Code knows a model by. The full id of a model is taken as well. */
extern const start_choice START_MODELS[START_MODEL_COUNT];

#endif
