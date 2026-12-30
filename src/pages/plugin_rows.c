#include "pages/plugin_rows.h"

#include <stdio.h>
#include <string.h>

#include "pages/claude_state.h"
#include "pages/plugin_work.h"
#include "text.h"

#define INSTALLED_ROW "installed/"
#define OFFERED_ROW "offered/"

int is_plugin_installed(const cJSON *plugin) {
    return cJSON_IsBool(member(plugin, "isOn"));
}

static const char *scope_of(const cJSON *plugin) {
    const char *scope = json_text(plugin, "scope");
    return scope == NULL ? "" : scope;
}

/** @implNote One plugin may be installed for the user and for a project too, so where it is installed is part of its row. */
static int is_same_plugin(const cJSON *one, const cJSON *other) {
    return strcmp(json_text(one, "id"), json_text(other, "id")) == 0 && strcmp(scope_of(one), scope_of(other)) == 0;
}

static int is_first(const cJSON *plugin) {
    for (const cJSON *before = plugin->prev; before != NULL && before->next != NULL; before = before->prev) {
        if (is_same_plugin(before, plugin)) {
            return 0;
        }
    }
    return 1;
}

const char *plugin_row(page_texts *texts, const cJSON *plugin) {
    const char *id = json_text(plugin, "id");
    if (!is_first(plugin)) {
        return NULL;
    }
    return is_plugin_installed(plugin) ? page_text_joined(texts, INSTALLED_ROW, scope_of(plugin), "/", id, NULL)
                                       : page_text_joined(texts, OFFERED_ROW, id, NULL);
}

/** What follows prefix in text, NULL for a text that begins otherwise. */
static const char *behind(const char *text, const char *prefix) {
    size_t length = strlen(prefix);
    return text != NULL && strncmp(text, prefix, length) == 0 ? text + length : NULL;
}

static const cJSON *installed_called(const cJSON *installed, const char *called) {
    const cJSON *plugin;
    cJSON_ArrayForEach(plugin, installed) {
        const char *id = behind(behind(called, scope_of(plugin)), "/");
        if (id != NULL && strcmp(id, json_text(plugin, "id")) == 0) {
            return plugin;
        }
    }
    return NULL;
}

const cJSON *plugin_of_row(const claude_pages *pages, const char *row) {
    const cJSON *plugins = page_answer(&pages->questions, QUESTION_PLUGINS);
    const char *installed = behind(row, INSTALLED_ROW);
    const char *offered = behind(row, OFFERED_ROW);
    return installed != NULL ? installed_called(member(plugins, "installed"), installed)
           : offered != NULL ? item_called(member(plugins, "offered"), "id", offered)
                             : NULL;
}

static int is_of_project(const cJSON *plugin) {
    return strcmp(scope_of(plugin), "project") == 0 || strcmp(scope_of(plugin), "local") == 0;
}

static int has_errors(const cJSON *plugin) {
    return cJSON_GetArraySize(member(plugin, "errors")) > 0;
}

terminal_cell plugin_standing(const claude_pages *pages, page_texts *texts, const cJSON *plugin) {
    const char *changing = plugin_work_said(pages, texts, json_text(plugin, "id"), json_text(plugin, "scope"));
    if (changing != NULL) {
        return (terminal_cell){changing, TERMINAL_ROLE_ACCENT_TEXT};
    }
    if (plugin_work_wants_command(pages, json_text(plugin, "id"), json_text(plugin, "scope"))) {
        return (terminal_cell){PLUGINS_COMMAND_WANTED, TERMINAL_ROLE_WARNING_TEXT};
    }
    if (!is_plugin_installed(plugin)) {
        return (terminal_cell){"on offer", TERMINAL_ROLE_TEXT_MUTED};
    }
    const char *said = page_text_joined(texts, cJSON_IsTrue(member(plugin, "isOn")) ? "on" : "off",
                                        has_errors(plugin) ? ", with an error" : "", is_of_project(plugin) ? ", in this project" : "",
                                        cJSON_IsTrue(member(plugin, "isBuiltIn")) ? ", came with Claude Code" : "", NULL);
    return (terminal_cell){said, has_errors(plugin) ? TERMINAL_ROLE_WARNING_TEXT : TERMINAL_ROLE_TEXT};
}

terminal_cell claude_plugins_said(const claude_pages *pages, page_texts *texts) {
    char on[32];
    char broken[48] = "";
    int count = 0;
    int broken_count = 0;
    const cJSON *plugin;
    const cJSON *plugins = page_answer(&pages->questions, QUESTION_PLUGINS);
    int has_failed = pages->questions.known[QUESTION_PLUGINS].state == SPISOR_PROGRAM_ASKING_FAILED;
    if (plugins == NULL || has_failed) {
        return (terminal_cell){claude_absence_said(pages, QUESTION_PLUGINS),
                               has_failed ? TERMINAL_ROLE_WARNING_TEXT : TERMINAL_ROLE_TEXT};
    }
    cJSON_ArrayForEach(plugin, member(plugins, "installed")) {
        count += cJSON_IsTrue(member(plugin, "isOn"));
        broken_count += has_errors(plugin);
    }
    snprintf(on, sizeof on, "%d on", count);
    if (broken_count > 0) {
        snprintf(broken, sizeof broken, ", %d with an error", broken_count);
    }
    return (terminal_cell){page_text_joined(texts, on, broken, NULL), broken_count > 0 ? TERMINAL_ROLE_WARNING_TEXT : TERMINAL_ROLE_TEXT};
}
