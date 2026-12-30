#include "start_settings.h"

#include <string.h>

#include "claude.h"
#include "cli/refusal.h"
#include "find_claude.h"
#include "json_edit.h"
#include "program/environment.h"
#include "said.h"
#include "settings_edit.h"
#include "settings_file.h"
#include "spisor/allocation.h"
#include "spisor/file.h"
#include "spisor/path.h"
#include "system.h"
#include "text.h"

const start_choice START_MODES[START_MODE_COUNT] = {{"default", "Manual"},
                                                    {"acceptEdits", "Accept edits"},
                                                    {"plan", "Plan"},
                                                    {"auto", "Auto"},
                                                    {"dontAsk", "Don't ask"},
                                                    {"bypassPermissions", "Bypass permissions"}};

const start_choice START_MODELS[START_MODEL_COUNT] = {{"default", "Default"},
                                                      {"best", "Best"},
                                                      {"fable", "Fable"},
                                                      {"opus", "Opus"},
                                                      {"opus[1m]", "Opus with 1M context"},
                                                      {"sonnet", "Sonnet"},
                                                      {"sonnet[1m]", "Sonnet with 1M context"},
                                                      {"haiku", "Haiku"},
                                                      {"opusplan", "Opus to plan, else Sonnet"}};

/** A change asked for; `path` names the file in a refusal. */
typedef struct setting_change {
    const char *path;
    start_setting setting;
    const char *seen;
    const char *wanted;
} setting_change;

static cJSON *key_of(start_setting setting) {
    static const char *const MODEL[1] = {"model"};
    static const char *const MODE[2] = {CLAUDE_PERMISSIONS_SETTING, CLAUDE_MODE_SETTING};
    return setting == START_MODEL ? cJSON_CreateStringArray(MODEL, 1) : cJSON_CreateStringArray(MODE, 2);
}

static const char *value_in(const cJSON *settings, start_setting setting) {
    return setting == START_MODEL ? json_text(settings, "model")
                                  : json_text(member(settings, CLAUDE_PERMISSIONS_SETTING), CLAUDE_MODE_SETTING);
}

static int is_foreign(const cJSON *value) {
    return value != NULL && !cJSON_IsNull(value) && !cJSON_IsString(value);
}

/** What settings hold where a start setting belongs that is none this program knows, NULL for nothing. */
static const char *foreign_in(const cJSON *settings) {
    const cJSON *permissions = member(settings, CLAUDE_PERMISSIONS_SETTING);
    if (is_foreign(member(settings, "model"))) {
        return " holds something else than text under model";
    }
    if (permissions != NULL && !cJSON_IsNull(permissions) && !cJSON_IsObject(permissions)) {
        return " holds something else than settings under " CLAUDE_PERMISSIONS_SETTING;
    }
    return is_foreign(member(permissions, CLAUDE_MODE_SETTING))
               ? " holds something else than text under " CLAUDE_PERMISSIONS_SETTING "." CLAUDE_MODE_SETTING
               : NULL;
}

/** Fills *settings, for the caller to free, with what text holds, NULL for nothing; 0 as parse_settings_text. */
static int parse_known(const char *path, const settings_text *text, cJSON **settings, cJSON **refusal) {
    if (!parse_settings_text(path, text, settings, refusal)) {
        return 0;
    }
    const char *message[2] = {path, foreign_in(*settings)};
    if (message[1] == NULL) {
        return 1;
    }
    *refusal = cli_refusal(message, 2, "look at it in an editor");
    cJSON_Delete(*settings);
    *settings = NULL;
    return 0;
}

static char *settings_path(const cJSON *environment, cJSON **refusal) {
    char *home = spisor_program_home(environment, CLAUDE_HOME_PLACES, CLAUDE_HOME_PLACE_COUNT, refusal);
    const char *segments[2] = {home, CLAUDE_SETTINGS_FILE};
    char *path = home == NULL ? NULL : spisor_path_join(IS_WINDOWS, segments, 2);
    spisor_memory_release(home);
    return path;
}

static cJSON *read_settings(const char *path, cJSON **refusal) {
    settings_text text;
    cJSON *held = NULL;
    cJSON *settings = NULL;
    if (!read_settings_text(path, &text, refusal)) {
        return NULL;
    }
    if (parse_known(path, &text, &held, refusal)) {
        settings = cJSON_CreateObject();
        settings = whole_or_nothing(settings, settings != NULL && cJSON_AddStringToObject(settings, "file", path) != NULL &&
                                                  add_optional_text(settings, "model", value_in(held, START_MODEL)) &&
                                                  add_optional_text(settings, "mode", value_in(held, START_MODE)));
    }
    cJSON_Delete(held);
    spisor_memory_release(text.bytes);
    return settings;
}

cJSON *start_settings(const cJSON *environment, cJSON **refusal) {
    char *path = settings_path(environment, refusal);
    cJSON *settings = path == NULL ? NULL : read_settings(path, refusal);
    spisor_memory_release(path);
    return settings;
}

static int is_same_value(const char *left, const char *right) {
    return left == NULL || right == NULL ? left == right : strcmp(left, right) == 0;
}

static size_t mark_length(const settings_text *text) {
    return text->bytes == NULL ? 0 : settings_mark_length((const uint8_t *)text->bytes, text->length);
}

static json_edit_outcome edit_text(const setting_change *change, const settings_text *now, int is_empty, json_edit_text *made) {
    cJSON *key = key_of(change->setting);
    cJSON *value = change->wanted == NULL ? NULL : cJSON_CreateString(change->wanted);
    json_edit_outcome outcome = JSON_EDIT_OUT_OF_MEMORY;
    size_t mark = mark_length(now);
    if (key == NULL || (change->wanted != NULL && value == NULL)) {
        outcome = JSON_EDIT_OUT_OF_MEMORY;
    } else if (is_empty) {
        outcome = json_edit_new_document(key, value, made) ? JSON_EDIT_DONE : JSON_EDIT_OUT_OF_MEMORY;
    } else if (value != NULL) {
        outcome = json_edit_set(now->bytes + mark, now->length - mark, key, value, made);
    } else {
        outcome = json_edit_remove(now->bytes + mark, now->length - mark, key, cJSON_GetArraySize(key) - 1, made);
    }
    cJSON_Delete(value);
    cJSON_Delete(key);
    return outcome;
}

/** Fills edited with what stands before the JSON in now, then made; 0 when memory runs out. */
static int join_mark(const settings_text *now, const json_edit_text *made, settings_text *edited) {
    size_t mark = mark_length(now);
    edited->length = mark + made->length;
    edited->bytes = spisor_memory_allocate(edited->length + 1);
    if (edited->bytes == NULL) {
        return 0;
    }
    if (mark > 0) {
        memcpy(edited->bytes, now->bytes, mark);
    }
    memcpy(edited->bytes + mark, made->bytes, made->length);
    edited->bytes[edited->length] = '\0';
    return 1;
}

static void refuse_change(const setting_change *change, const char *why, const char *fix, cJSON **refusal) {
    const char *message[2] = {change->path, why};
    *refusal = cli_refusal(message, 2, fix);
}

/** @implNote Claude Code 2.1.358 reads UTF-16 and writes the whole file anew in UTF-8, so no change of it keeps the rest. */
static int is_changeable(const setting_change *change, const settings_text *now, cJSON **refusal) {
    if (now->bytes == NULL || !is_utf16_settings((const uint8_t *)now->bytes, now->length)) {
        return 1;
    }
    refuse_change(change, " is written in UTF-16, which Claude Code reads but does not write", "save it as UTF-8 in an editor",
                  refusal);
    return 0;
}

static settings_edit_outcome make_change(const setting_change *change, const settings_text *now, int is_empty,
                                         settings_text *edited, cJSON **refusal) {
    json_edit_text made = {NULL, 0, {0, 0, 0}};
    json_edit_outcome outcome = edit_text(change, now, is_empty, &made);
    if (outcome == JSON_EDIT_MALFORMED) {
        refuse_change(change, " is written in a way this loader cannot change", "set it in an editor", refusal);
    }
    int is_made = outcome == JSON_EDIT_DONE && join_mark(now, &made, edited);
    spisor_memory_release(made.bytes);
    return is_made ? SETTINGS_EDITED : SETTINGS_REFUSED;
}

static settings_edit_outcome apply(const void *context, const settings_text *now, settings_text *edited, cJSON **refusal) {
    const setting_change *change = context;
    cJSON *settings = NULL;
    if (!parse_known(change->path, now, &settings, refusal)) {
        return SETTINGS_REFUSED;
    }
    const char *value = value_in(settings, change->setting);
    int is_as_seen = is_same_value(value, change->seen);
    int is_as_wanted = is_same_value(value, change->wanted);
    int is_empty = settings == NULL;
    cJSON_Delete(settings);
    if (!is_as_seen || is_as_wanted) {
        return SETTINGS_LEFT;
    }
    return is_changeable(change, now, refusal) ? make_change(change, now, is_empty, edited, refusal) : SETTINGS_REFUSED;
}

static int make_folder_of(const cJSON *environment, cJSON **refusal) {
    char *home = spisor_program_home(environment, CLAUDE_HOME_PLACES, CLAUDE_HOME_PLACE_COUNT, refusal);
    spisor_status made = home == NULL ? SPISOR_OUT_OF_MEMORY : spisor_make_directories(home);
    if (made == SPISOR_REFUSED) {
        const char *message[2] = {home, " cannot be made"};
        *refusal = cli_refusal(message, 2, "see to it that you may write there");
    }
    spisor_memory_release(home);
    return made == SPISOR_OK;
}

cJSON *change_start_setting(const cJSON *environment, start_setting setting, const char *seen, const char *wanted,
                            cJSON **refusal) {
    char *path = make_folder_of(environment, refusal) ? settings_path(environment, refusal) : NULL;
    if (path == NULL) {
        return NULL;
    }
    setting_change change = {path, setting, seen, wanted};
    settings_edit_outcome outcome = edit_settings(path, apply, &change, refusal);
    cJSON *answer = outcome == SETTINGS_REFUSED ? NULL : cJSON_CreateObject();
    answer = whole_or_nothing(answer, answer != NULL &&
                                          cJSON_AddBoolToObject(answer, "isChanged", outcome == SETTINGS_EDITED) != NULL &&
                                          add_new_item(answer, "settings", read_settings(path, refusal)));
    spisor_memory_release(path);
    return answer;
}
