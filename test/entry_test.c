#include <string.h>

#include "check.h"
#include "entry.h"
#include "json_of.h"
#include "settled_changes.h"
#include "spisor/allocation.h"
#include "spisor/file.h"
#include "spisor/json_write.h"

/** @file The entry against the one 1.15.0 wrote, whose hooks started spisor-host and named the loader after the word. */

#define ID "claude-code-loader"
#define ROOT "<state>/entries/sample-loader"
#define STARTER "<cache>/boot/spisor-boot"
#define HOOKS_FILE ROOT "/hooks/hooks.json"
#define SETTINGS_FILE "<home>/settings.json"

static const cJSON *member(const cJSON *object, const char *name) {
    return cJSON_GetObjectItemCaseSensitive(object, name);
}

/** path with every separator a slash, kept until the next but one is asked for. */
static const char *portable(const char *path) {
    static char texts[2][512];
    static int next = 0;
    char *text = texts[next = !next];
    snprintf(text, sizeof texts[0], "%s", path == NULL ? "" : path);
    for (char *at = strchr(text, '\\'); at != NULL; at = strchr(at, '\\')) {
        *at = '/';
    }
    return text;
}

static const cJSON *change_at(const cJSON *entry, const char *kind, const char *path) {
    const cJSON *change;
    cJSON_ArrayForEach(change, entry) {
        if (strcmp(member(change, "kind")->valuestring, kind) == 0 &&
            strcmp(portable(cJSON_GetStringValue(member(change, "path"))), path) == 0) {
            return change;
        }
    }
    fprintf(stderr, "no %s at %s\n", kind, path);
    check_failures++;
    return NULL;
}

static cJSON *read_json(const char *path) {
    size_t length = 0;
    uint8_t *text = spisor_read_file_reporting(path, &length, &(spisor_read_outcome){SPISOR_READ_FAILED});
    cJSON *json = text == NULL ? NULL : json_of(text, length);
    spisor_memory_release(text);
    CHECK(json != NULL);
    return json;
}

static cJSON *hook_of(const cJSON *hooks, int group) {
    const cJSON *groups = member(member(hooks, "hooks"), "SessionStart");
    return cJSON_GetArrayItem(member(cJSON_GetArrayItem(groups, group), "hooks"), 0);
}

/** Has group count at the starts matcher names, which stands in front of its hooks. */
static void set_matcher(cJSON *group, const char *matcher) {
    cJSON *hooks = cJSON_DetachItemFromObjectCaseSensitive(group, "hooks");
    cJSON_DeleteItemFromObjectCaseSensitive(group, "matcher");
    cJSON_AddStringToObject(group, "matcher", matcher);
    cJSON_AddItemToObject(group, "hooks", hooks);
}

/** The hooks file of 1.15.0 as this program writes it, freed: its hooks start the program of the loader, when needed. */
static char *hooks_from(const char *earlier) {
    static const char *const WORDS[2][3] = {{ID, "hook", "session-start"}, {ID, "hook", "told-at-launch"}};
    static const char *const MATCHERS[2] = {"startup|resume|clear|fork", "startup|resume|fork"};
    cJSON *hooks = json_of(earlier, strlen(earlier));
    for (int group = 0; group < 2; group++) {
        set_matcher(cJSON_GetArrayItem(member(member(hooks, "hooks"), "SessionStart"), group), MATCHERS[group]);
        cJSON_ReplaceItemInObjectCaseSensitive(hook_of(hooks, group), "args", cJSON_CreateStringArray(WORDS[group], 3));
    }
    char *text = spisor_json_stringify_pretty(hooks);
    size_t length = strlen(text);
    char *ended = spisor_memory_reallocate(text, length + 2);
    memcpy(ended + length, "\n", 2);
    cJSON_Delete(hooks);
    return ended;
}

static void expect_file(const cJSON *entry, const char *path, const char *earlier) {
    const cJSON *change = change_at(entry, "file", path);
    char *expected = strcmp(path, HOOKS_FILE) == 0 ? hooks_from(earlier) : spisor_memory_duplicate_text(earlier);
    check_text(cJSON_GetStringValue(member(change, "content")), expected, path);
    spisor_memory_release(expected);
}

/** Expects the members the entry sets to make the settings text says, of a home that has none. */
static void expect_settings(const cJSON *entry, const char *text) {
    cJSON *expected = json_of(text, strlen(text));
    cJSON *made = cJSON_CreateObject();
    const cJSON *change;
    cJSON_ArrayForEach(change, entry) {
        if (strcmp(member(change, "kind")->valuestring, "json-key") == 0) {
            const cJSON *key = member(change, "key");
            cJSON *group = cJSON_AddObjectToObject(made, cJSON_GetArrayItem(key, 0)->valuestring);
            check_text(portable(cJSON_GetStringValue(member(change, "file"))), SETTINGS_FILE, "the settings file");
            CHECK(cJSON_GetArraySize(key) == 2);
            cJSON_AddItemToObject(group, cJSON_GetArrayItem(key, 1)->valuestring,
                                  cJSON_Duplicate(member(change, "value"), 1));
        }
    }
    CHECK(cJSON_Compare(made, expected, 1));
    cJSON_Delete(made);
    cJSON_Delete(expected);
}

static void it_is_the_entry_of_1_15_0_but_for_the_hooks_words(void) {
    cJSON *written = read_json(WRITTEN_ENTRY_PATH);
    cJSON *entry = claude_entry("<home>", ROOT, STARTER, ID);
    const cJSON *file;
    cJSON_ArrayForEach(file, written) {
        if (cJSON_IsNull(file)) {
            change_at(entry, "directory", file->string);
        } else if (strcmp(file->string, SETTINGS_FILE) == 0) {
            expect_settings(entry, file->valuestring);
        } else {
            expect_file(entry, file->string, file->valuestring);
        }
    }
    change_at(entry, "directory", "<state>/entries");
    change_at(entry, "directory", "<home>");
    CHECK(cJSON_GetArraySize(entry) == cJSON_GetArraySize(written) + 3);
    cJSON_Delete(entry);
    cJSON_Delete(written);
}

/** Whether matcher, names with a bar between, has source among them; Claude Code reads one without other signs so. */
static int is_matched(const char *matcher, const char *source) {
    size_t length = strlen(source);
    for (const char *at = matcher; at != NULL; at = strchr(at, '|')) {
        at += *at == '|';
        if (strncmp(at, source, length) == 0 && (at[length] == '|' || at[length] == '\0')) {
            return 1;
        }
    }
    return 0;
}

/** Writes to events those hooks start this program for at a start of source, with a space behind each. */
static void events_at(const cJSON *hooks, const char *source, char *events, size_t size) {
    const cJSON *group;
    events[0] = '\0';
    cJSON_ArrayForEach(group, member(member(hooks, "hooks"), "SessionStart")) {
        const char *matcher = cJSON_GetStringValue(member(group, "matcher"));
        const cJSON *hook = cJSON_GetArrayItem(member(group, "hooks"), 0);
        if (matcher == NULL || is_matched(matcher, source)) {
            size_t length = strlen(events);
            snprintf(events + length, size - length, "%s ", cJSON_GetArrayItem(member(hook, "args"), 2)->valuestring);
        }
    }
}

static void each_hook_runs_only_at_the_starts_it_is_for(void) {
    static const char *const EXPECTED[][2] = {{"startup", "session-start told-at-launch "},
                                              {"resume", "session-start told-at-launch "},
                                              {"fork", "session-start told-at-launch "},
                                              {"clear", "session-start "},
                                              {"compact", ""}};
    cJSON *entry = claude_entry("<home>", ROOT, STARTER, ID);
    const char *text = cJSON_GetStringValue(member(change_at(entry, "file", HOOKS_FILE), "content"));
    cJSON *hooks = json_of(text, strlen(text));
    char events[128];
    for (size_t index = 0; index < sizeof EXPECTED / sizeof *EXPECTED; index++) {
        events_at(hooks, EXPECTED[index][0], events, sizeof events);
        check_text(events, EXPECTED[index][1], EXPECTED[index][0]);
    }
    cJSON_Delete(hooks);
    cJSON_Delete(entry);
}

static void the_runtime_is_handed_what_it_says(void) {
    settled_changes changes;
    cJSON *entry = claude_entry("<home>", ROOT, STARTER, ID);
    CHECK(settled_changes_open(&changes, entry) && changes.count == (size_t)cJSON_GetArraySize(entry));
    const runtime_change *folder = changes.settled[0].change;
    const runtime_change *setting = changes.settled[changes.count - 1].change;
    CHECK(folder->kind == RUNTIME_CHANGE_KIND_DIRECTORY && folder->value == NULL && folder->file == NULL);
    CHECK(setting->kind == RUNTIME_CHANGE_KIND_JSON_KEY && setting->create == 1 && setting->key_count == 2);
    check_text(setting->key[0], "extraKnownMarketplaces", "the group");
    check_text(setting->key[1], "spisor", "the member");
    const spisor_value *source = spisor_value_member(setting->value, "source", strlen("source"));
    CHECK(source != NULL && source->kind == SPISOR_VALUE_RECORD);
    settled_changes_close(&changes);
    cJSON_Delete(entry);
}

int main(void) {
    it_is_the_entry_of_1_15_0_but_for_the_hooks_words();
    each_hook_runs_only_at_the_starts_it_is_for();
    the_runtime_is_handed_what_it_says();
    return check_summary("entry_test");
}
