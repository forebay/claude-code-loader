#include "plugins.h"

#include <string.h>

#include "claude.h"
#include "cli/refusal.h"
#include "program/command_answer.h"
#include "said.h"
#include "spisor/allocation.h"
#include "text.h"
#include "visible_text.h"

#define PLUGINS_MILLISECONDS 60000
/** A plugin may be fetched, and a command of its marketplace may take ten minutes by itself. */
#define CHANGE_MILLISECONDS 900000

#define BUILT_IN_MARKETPLACE "builtin"

/** As add_text_or_null, with what is not seen of the text made visible. */
static int add_visible_text(cJSON *to, const char *as, const cJSON *from, const char *name) {
    return add_visible(to, as, json_text(from, name));
}

/**
 * Adds the name, as `as`, and the marketplace of id, `name@marketplace`, each null without one; `shown` is the name where
 * the plugin has one to show, NULL for none.
 */
static int add_name_and_marketplace(cJSON *plugin, const char *as, const char *id, const char *shown) {
    const char *at = id == NULL ? NULL : strrchr(id, '@');
    char *name = id == NULL ? NULL : spisor_memory_duplicate_text(id);
    int is_whole = id == NULL || name != NULL;
    if (name != NULL && at != NULL) {
        name[at - id] = '\0';
    }
    is_whole = is_whole && add_visible(plugin, as, id != NULL && shown != NULL ? shown : name) &&
               add_visible(plugin, "marketplace", at == NULL ? NULL : at + 1);
    spisor_memory_release(name);
    return is_whole;
}

/** The texts of list, any other item left out; an empty array for no list. */
static cJSON *texts_of(const cJSON *list) {
    cJSON *texts = cJSON_CreateArray();
    int is_whole = texts != NULL;
    const cJSON *item;
    cJSON_ArrayForEach(item, items_of(list)) {
        is_whole = is_whole && (!cJSON_IsString(item) || add_text_to(texts, item->valuestring));
    }
    return whole_or_nothing(texts, is_whole);
}

/** @implNote A plugin of a marketplace has a `description` where one of Claude Code's own has a `summary`. */
static int add_summary(cJSON *plugin, const cJSON *told) {
    return add_text_or_null(plugin, "summary", told, json_text(told, "summary") != NULL ? "summary" : "description");
}

static cJSON *read_installed(const cJSON *told, const char *id) {
    cJSON *plugin = cJSON_CreateObject();
    const char *at = strrchr(id, '@');
    int is_built_in = at != NULL && strcmp(at + 1, BUILT_IN_MARKETPLACE) == 0;
    int is_whole = plugin != NULL && cJSON_AddStringToObject(plugin, "id", id) != NULL &&
                   add_name_and_marketplace(plugin, "name", id, json_text(told, "displayName")) &&
                   add_text_or_null(plugin, "version", told, "version") &&
                   add_text_or_null(plugin, "scope", told, "scope") &&
                   cJSON_AddBoolToObject(plugin, "isOn", cJSON_IsTrue(member(told, "enabled"))) != NULL &&
                   cJSON_AddBoolToObject(plugin, "isBuiltIn", is_built_in) != NULL && add_summary(plugin, told) &&
                   add_new_item(plugin, "errors", texts_of(member(told, "errors")));
    return whole_or_nothing(plugin, is_whole);
}

static cJSON *read_offered(const cJSON *told, const char *id) {
    cJSON *plugin = cJSON_CreateObject();
    int is_whole = plugin != NULL && cJSON_AddStringToObject(plugin, "id", id) != NULL &&
                   add_name_and_marketplace(plugin, "name", id, NULL) && add_summary(plugin, told);
    return whole_or_nothing(plugin, is_whole);
}

static int is_installed(const cJSON *installed, const char *id) {
    const cJSON *told;
    cJSON_ArrayForEach(told, installed) {
        const char *other = json_text(told, "id");
        if (other != NULL && strcmp(other, id) == 0) {
            return 1;
        }
    }
    return 0;
}

static cJSON *read_all_installed(const cJSON *installed) {
    cJSON *plugins = cJSON_CreateArray();
    int is_whole = plugins != NULL;
    const cJSON *told;
    cJSON_ArrayForEach(told, installed) {
        const char *id = json_text(told, "id");
        is_whole = is_whole && (id == NULL || add_list_item(plugins, read_installed(told, id)));
    }
    return whole_or_nothing(plugins, is_whole);
}

/** @implNote Claude Code 2.1.358 offers an installed plugin again while no settings file names it. */
static cJSON *read_all_offered(const cJSON *available, const cJSON *installed) {
    cJSON *plugins = cJSON_CreateArray();
    int is_whole = plugins != NULL;
    const cJSON *told;
    cJSON_ArrayForEach(told, items_of(available)) {
        const char *id = json_text(told, "pluginId");
        int is_new = id != NULL && !is_installed(installed, id);
        is_whole = is_whole && (!is_new || add_list_item(plugins, read_offered(told, id)));
    }
    return whole_or_nothing(plugins, is_whole);
}

static cJSON *read_plugins(const spisor_program_asked_place *place, const cli_quiet_answer *said, cJSON **refusal) {
    cJSON *told = spisor_program_said_json(said, CLAUDE_BINARY " plugin list --json --available", refusal);
    (void)place;
    if (told == NULL) {
        return NULL;
    }
    const cJSON *installed = cJSON_IsArray(told) ? told : member(told, "installed");
    cJSON *plugins = NULL;
    if (!cJSON_IsArray(installed)) {
        const char *message = "claude plugin list --json --available did not answer with a list";
        *refusal = cli_refusal(&message, 1, "update Claude Code, or this loader when Claude Code is newer");
    } else {
        plugins = cJSON_CreateObject();
        plugins = whole_or_nothing(
            plugins, plugins != NULL && add_new_item(plugins, "installed", read_all_installed(installed)) &&
                         add_new_item(plugins, "offered", read_all_offered(member(told, "available"), installed)));
    }
    cJSON_Delete(told);
    return plugins;
}

static const char *const LIST_WORDS[] = {"plugin", "list", "--json", "--available", NULL};

const spisor_program_question CLAUDE_PLUGINS_QUESTION = {LIST_WORDS, PLUGINS_MILLISECONDS, read_plugins, 0, 0};

static int add_command_text(cJSON *command, const char *text) {
    char *visible = visible_command(text);
    int is_added = visible != NULL && cJSON_AddStringToObject(command, "text", visible) != NULL;
    spisor_memory_release(visible);
    return is_added;
}

/** The command a marketplace wants to run, null when it wants none. One without an agreement cannot be agreed to. */
static cJSON *read_command(const cJSON *shown) {
    const char *id = json_text(shown, "pluginId");
    const char *text = json_text(shown, "command");
    if (text == NULL) {
        return cJSON_CreateNull();
    }
    cJSON *command = cJSON_CreateObject();
    return whole_or_nothing(command, command != NULL && add_name_and_marketplace(command, "plugin", id, NULL) &&
                                         add_command_text(command, text) &&
                                         add_text_or_null(command, "agreement", shown, "sha256"));
}

static int is_update_of_nothing(const cJSON *told) {
    const char *outcome = json_text(told, "updateOutcome");
    return outcome != NULL && strcmp(outcome, "up_to_date") == 0;
}

static cJSON *read_change(const spisor_program_asked_place *place, const cli_quiet_answer *said, cJSON **refusal) {
    cJSON *told = said_of_change(said, CLAUDE_BINARY " plugin", refusal);
    (void)place;
    if (told == NULL) {
        return NULL;
    }
    const char *outcome = json_text(told, "outcome");
    int was_before = cJSON_IsTrue(member(told, "alreadyInGoalState")) || is_update_of_nothing(told);
    int is_done = was_before || (outcome != NULL && strcmp(outcome, "ok") == 0);
    cJSON *change = NULL;
    if (outcome == NULL) {
        const char *message = "claude plugin did not say whether it is done";
        *refusal = cli_refusal(&message, 1, SPISOR_PROGRAM_LOOK_AGAIN);
    } else {
        change = cJSON_CreateObject();
        change = whole_or_nothing(change, change != NULL && cJSON_AddBoolToObject(change, "isDone", is_done) != NULL &&
                                              add_visible_text(change, "message", told, "message") &&
                                              cJSON_AddBoolToObject(change, "needsRestart", is_done && !was_before) != NULL &&
                                              add_new_item(change, "command", read_command(is_done ? NULL : member(told, "shownCommand"))));
    }
    cJSON_Delete(told);
    return change;
}

static const char *const CHANGE_WORDS[] = {"plugin", NULL};

const spisor_program_question CLAUDE_PLUGIN_CHANGE = {CHANGE_WORDS, CHANGE_MILLISECONDS, read_change, 1, 0};

static int add_change(cJSON *words, plugin_change change) {
    static const char *const WORDS[] = {"enable", "disable", "update", "install", "uninstall"};
    return change == PLUGIN_ADD_MARKETPLACE ? add_text_to(words, "marketplace") && add_text_to(words, "add")
                                            : add_text_to(words, WORDS[change]);
}

/** Adds option and its value, nothing for a NULL one; 0 when memory runs out. */
static int add_option(cJSON *words, const char *option, const char *value) {
    return value == NULL || (add_text_to(words, option) && add_text_to(words, value));
}

cJSON *plugin_change_words(plugin_change change, const char *id, const char *scope, const char *agreement) {
    cJSON *words = cJSON_CreateArray();
    int is_whole = words != NULL && add_change(words, change) && add_text_to(words, "--json") &&
                   add_option(words, "--scope", scope) && add_option(words, "--accept-command", agreement) &&
                   add_text_to(words, "--") && add_text_to(words, id);
    return whole_or_nothing(words, is_whole);
}
