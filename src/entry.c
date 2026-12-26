#include "entry.h"

#include <string.h>

#include "claude.h"
#include "hook_events.h"
#include "spisor/allocation.h"
#include "spisor/json_write.h"
#include "spisor/path.h"
#include "user_environment.h"

#define MARKETPLACE_NAME "spisor"
#define PLUGIN_NAME "spisor"
#define PLUGIN_DESCRIPTION "Registers the spisor host each time a session starts"
#define ENABLED_PLUGIN PLUGIN_NAME "@" MARKETPLACE_NAME
#define HOOK_SECONDS 30

/** Adds item to list and frees it when that fails; 0 for a NULL item too. */
static int add_item(cJSON *list, cJSON *item) {
    if (item != NULL && cJSON_AddItemToArray(list, item)) {
        return 1;
    }
    cJSON_Delete(item);
    return 0;
}

/** Adds item to object under name and frees it when that fails; 0 for a NULL item too. */
static int add_member(cJSON *object, const char *name, cJSON *item) {
    if (item != NULL && cJSON_AddItemToObject(object, name, item)) {
        return 1;
    }
    cJSON_Delete(item);
    return 0;
}

static int add_text(cJSON *object, const char *name, const char *text) {
    return cJSON_AddStringToObject(object, name, text) != NULL;
}

/** Frees object and answers NULL unless it is_whole. */
static cJSON *whole(cJSON *object, int is_whole) {
    if (is_whole) {
        return object;
    }
    cJSON_Delete(object);
    return NULL;
}

static char *path_below(const char *folder, const char *rest) {
    const char *segments[2] = {folder, rest};
    return spisor_path_join(IS_WINDOWS, segments, 2);
}

static int add_folder(cJSON *changes, const char *folder, const char *rest) {
    char *path = path_below(folder, rest);
    cJSON *change = path == NULL ? NULL : cJSON_CreateObject();
    int is_whole = change != NULL && add_text(change, "kind", "directory") && add_text(change, "path", path);
    spisor_memory_release(path);
    return add_item(changes, whole(change, is_whole));
}

/** content as it stands in a file, freed; content is freed. */
static char *file_text(cJSON *content) {
    char *text = content == NULL ? NULL : spisor_json_stringify_pretty(content);
    size_t length = text == NULL ? 0 : strlen(text);
    char *ended = text == NULL ? NULL : spisor_memory_reallocate(text, length + 2);
    cJSON_Delete(content);
    if (ended == NULL) {
        spisor_memory_release(text);
        return NULL;
    }
    memcpy(ended + length, "\n", 2);
    return ended;
}

/** Adds the file at rest below root that holds content, which is freed. */
static int add_file(cJSON *changes, const char *root, const char *rest, cJSON *content) {
    char *path = path_below(root, rest);
    char *text = file_text(content);
    cJSON *change = path == NULL || text == NULL ? NULL : cJSON_CreateObject();
    int is_whole = change != NULL && add_text(change, "kind", "file") && add_text(change, "path", path) &&
                   add_text(change, "content", text);
    spisor_memory_release(path);
    spisor_memory_release(text);
    return add_item(changes, whole(change, is_whole));
}

/** Adds member of the group in Claude Code's settings, set to value, which is freed when it cannot be added. */
static int add_setting(cJSON *changes, const char *home, const char *group, const char *member, cJSON *value) {
    const char *key[2] = {group, member};
    char *file = path_below(home, CLAUDE_SETTINGS_FILE);
    cJSON *change = file == NULL ? NULL : cJSON_CreateObject();
    int is_whole = change != NULL && add_text(change, "kind", "json-key") && add_text(change, "file", file) &&
                   add_member(change, "key", cJSON_CreateStringArray(key, 2));
    spisor_memory_release(file);
    if (!is_whole) {
        cJSON_Delete(value);
    }
    return add_item(changes, whole(change, is_whole && add_member(change, "value", value)));
}

static cJSON *marketplace(void) {
    return cJSON_Parse("{\"name\": \"" MARKETPLACE_NAME "\", \"owner\": {\"name\": \"" MARKETPLACE_NAME "\"}, "
                       "\"description\": \"Starts the spisor host when Claude Code starts\", "
                       "\"plugins\": [{\"name\": \"" PLUGIN_NAME "\", \"source\": \".\", "
                       "\"description\": \"" PLUGIN_DESCRIPTION "\"}]}");
}

static cJSON *plugin(void) {
    return cJSON_Parse("{\"name\": \"" PLUGIN_NAME "\", \"description\": \"" PLUGIN_DESCRIPTION "\"}");
}

/** Adds the hook that has starter start the host id for event, at the starts matcher names, or at each when it is NULL. */
static int add_hook(cJSON *groups, const char *matcher, const char *starter, const char *id, const char *event) {
    const char *words[3] = {id, HOOK_WORD, event};
    cJSON *group = cJSON_CreateObject();
    int is_whole = group != NULL && (matcher == NULL || add_text(group, "matcher", matcher));
    cJSON *hooks = is_whole ? cJSON_AddArrayToObject(group, "hooks") : NULL;
    cJSON *hook = hooks == NULL ? NULL : cJSON_CreateObject();
    int is_hook = hook != NULL && add_text(hook, "type", "command") && add_text(hook, "command", starter) &&
                  add_member(hook, "args", cJSON_CreateStringArray(words, 3)) &&
                  cJSON_AddNumberToObject(hook, "timeout", HOOK_SECONDS) != NULL;
    is_whole = hooks != NULL && add_item(hooks, whole(hook, is_hook));
    return add_item(groups, whole(group, is_whole));
}

static cJSON *hooks_file(const char *starter, const char *id) {
    cJSON *file = cJSON_CreateObject();
    cJSON *events = file == NULL ? NULL : cJSON_AddObjectToObject(file, "hooks");
    cJSON *groups = events == NULL ? NULL : cJSON_AddArrayToObject(events, CLAUDE_START_EVENT);
    return whole(file, groups != NULL && add_hook(groups, NULL, starter, id, HOOK_SESSION_START) &&
                           add_hook(groups, CLAUDE_START_ANEW, starter, id, HOOK_TOLD_AT_LAUNCH));
}

static cJSON *marketplace_source(const char *root) {
    cJSON *value = cJSON_CreateObject();
    cJSON *source = value == NULL ? NULL : cJSON_AddObjectToObject(value, "source");
    return whole(value, source != NULL && add_text(source, "source", "directory") && add_text(source, "path", root));
}

/** @implNote The folder above root holds the entries of every host, so nobody but the changes can take it away again. */
static int add_folders(cJSON *changes, const char *home, const char *root) {
    return add_folder(changes, root, "..") && add_folder(changes, root, ".") &&
           add_folder(changes, root, CLAUDE_PLUGIN_FOLDER) && add_folder(changes, root, CLAUDE_HOOKS_FOLDER) &&
           add_folder(changes, home, ".");
}

cJSON *claude_entry(const char *home, const char *root, const char *starter, const char *id) {
    cJSON *changes = cJSON_CreateArray();
    int is_whole =
        changes != NULL && add_folders(changes, home, root) &&
        add_file(changes, root, CLAUDE_PLUGIN_FOLDER "/" CLAUDE_MARKETPLACE_FILE, marketplace()) &&
        add_file(changes, root, CLAUDE_PLUGIN_FOLDER "/" CLAUDE_PLUGIN_FILE, plugin()) &&
        add_file(changes, root, CLAUDE_HOOKS_FOLDER "/" CLAUDE_HOOKS_FILE, hooks_file(starter, id)) &&
        add_setting(changes, home, CLAUDE_ENABLED_PLUGINS_SETTING, ENABLED_PLUGIN, cJSON_CreateTrue()) &&
        add_setting(changes, home, CLAUDE_MARKETPLACES_SETTING, MARKETPLACE_NAME, marketplace_source(root));
    return whole(changes, is_whole);
}
