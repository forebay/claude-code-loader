#include "pages/own.h"

#include <stdio.h>
#include <string.h>

#include "pages/claude_state.h"
#include "pages/paint.h"
#include "pages/plugin_rows.h"
#include "pages/plugin_work.h"
#include "spisor/allocation.h"
#include "text.h"

#define AGAIN_ROW "again"
#define MARKETPLACE_ROW "marketplace"
#define ON_KEY "o"
#define OFF_KEY "f"
#define UPDATE_KEY "u"
#define REMOVE_KEY "d"
#define ADD_KEY "a"
#define AGAIN_KEY "r"
#define COMMAND_KEY_LABEL "show the command"
#define COMMAND_ABOUT "Enter shows it. Nothing runs before you say yes."

/** A key of a plugin's row, and the plugins that have it. */
typedef struct plugin_key {
    const char *key;
    const char *label;
    plugin_change change;
    int is_for_installed;
    /** Whether only one that is on, or only one that is off, has it; -1 for both. */
    int is_for_on;
    int is_for_built_in;
} plugin_key;

static const plugin_key KEYS[] = {{OFF_KEY, "switch off", PLUGIN_SWITCH_OFF, 1, 1, 1},
                                  {ON_KEY, "switch on", PLUGIN_SWITCH_ON, 1, 0, 1},
                                  {UPDATE_KEY, "update", PLUGIN_UPDATE, 1, -1, 0},
                                  {REMOVE_KEY, "remove", PLUGIN_REMOVE, 1, -1, 0},
                                  {ADD_KEY, "add", PLUGIN_ADD, 0, -1, 0}};
#define KEY_COUNT (sizeof KEYS / sizeof *KEYS)

static int has_key(const claude_pages *pages, const cJSON *plugin, const plugin_key *key) {
    int is_on = cJSON_IsTrue(member(plugin, "isOn"));
    return !pages->work.is_running && key->is_for_installed == is_plugin_installed(plugin) &&
           (key->is_for_on < 0 || key->is_for_on == is_on) && (key->is_for_built_in || !cJSON_IsTrue(member(plugin, "isBuiltIn")));
}

static int wants_command(const claude_pages *pages, const cJSON *plugin) {
    return plugin_work_wants_command(pages, json_text(plugin, "id"), json_text(plugin, "scope"));
}

static void name_keys(const claude_pages *pages, const cJSON *plugin, page_row *row) {
    size_t count = 0;
    row->keys[count++] = (terminal_key){PAGE_ENTER, wants_command(pages, plugin) ? COMMAND_KEY_LABEL : "details"};
    for (size_t index = 0; index < KEY_COUNT; index++) {
        if (has_key(pages, plugin, &KEYS[index])) {
            row->keys[count++] = (terminal_key){KEYS[index].key, KEYS[index].label};
        }
    }
}

/** The first thing that is wrong with plugin and what it is for, or where its change goes on. */
static const char *about_plugin(const claude_pages *pages, page_texts *texts, const cJSON *plugin) {
    char more[48] = "";
    const cJSON *errors = member(plugin, "errors");
    int count = cJSON_GetArraySize(errors);
    if (plugin_work_said(pages, texts, json_text(plugin, "id"), json_text(plugin, "scope")) != NULL) {
        return "It goes on when you leave this page.";
    }
    if (wants_command(pages, plugin)) {
        return COMMAND_ABOUT;
    }
    if (count == 0) {
        return page_text_visible(texts, json_text(plugin, "summary"));
    }
    if (count > 1) {
        snprintf(more, sizeof more, " (and %d more, see its details)", count - 1);
    }
    return page_text_joined(texts, page_text_visible(texts, cJSON_GetStringValue(cJSON_GetArrayItem(errors, 0))), more, NULL);
}

static void tell_installed(const claude_pages *pages, page_texts *texts, const cJSON *installed) {
    static const page_column COLUMNS[] = {{"Plugin", 0}, {"Marketplace", 2}, {"Version", 1}, {"How it stands", 0}};
    const cJSON *plugin;
    if (cJSON_GetArraySize(installed) == 0) {
        return;
    }
    paint_columns(pages->writer, COLUMNS, 4);
    cJSON_ArrayForEach(plugin, installed) {
        int is_built_in = cJSON_IsTrue(member(plugin, "isBuiltIn"));
        const char *marketplace = is_built_in ? NULL : json_text(plugin, "marketplace");
        page_row row = {.id = plugin_row(texts, plugin),
                        .label = json_text(plugin, "name"),
                        .cells = {{marketplace == NULL ? "" : marketplace, TERMINAL_ROLE_TEXT_MUTED},
                                  {page_text_visible(texts, json_text(plugin, "version")), TERMINAL_ROLE_TEXT_MUTED},
                                  plugin_standing(pages, texts, plugin)},
                        .about = about_plugin(pages, texts, plugin)};
        name_keys(pages, plugin, &row);
        paint_row(pages->writer, &row);
    }
}

/** What a change does with a plugin on offer or what its marketplace wants, else which marketplace that is. */
static terminal_cell offered_standing(const claude_pages *pages, page_texts *texts, const cJSON *plugin) {
    const char *marketplace = json_text(plugin, "marketplace");
    int is_changing = plugin_work_said(pages, texts, json_text(plugin, "id"), NULL) != NULL;
    return is_changing || wants_command(pages, plugin)
               ? plugin_standing(pages, texts, plugin)
               : (terminal_cell){marketplace == NULL ? "" : marketplace, TERMINAL_ROLE_TEXT_MUTED};
}

static void tell_offered(const claude_pages *pages, page_texts *texts, const cJSON *offered) {
    static const page_column COLUMNS[] = {{"", 0}, {"", 1}, {"", 2}};
    char heading[48];
    const cJSON *plugin;
    if (cJSON_GetArraySize(offered) == 0) {
        return;
    }
    snprintf(heading, sizeof heading, "On offer, %d", cJSON_GetArraySize(offered));
    pages->writer->heading(pages->writer->context, page_text_joined(texts, heading, NULL));
    paint_columns(pages->writer, COLUMNS, 3);
    cJSON_ArrayForEach(plugin, offered) {
        const char *about = about_plugin(pages, texts, plugin);
        page_row row = {.id = plugin_row(texts, plugin),
                        .label = json_text(plugin, "name"),
                        .cells = {offered_standing(pages, texts, plugin),
                                  {about, TERMINAL_ROLE_TEXT}},
                        .about = about};
        name_keys(pages, plugin, &row);
        paint_row(pages->writer, &row);
    }
}

static void tell_marketplace(const claude_pages *pages, page_texts *texts) {
    const char *changing = plugin_work_said(pages, texts, NULL, NULL);
    int is_wanted = plugin_work_wants_command(pages, NULL, NULL);
    terminal_cell standing = {is_wanted ? PLUGINS_COMMAND_WANTED : changing == NULL ? "" : changing,
                              is_wanted ? TERMINAL_ROLE_WARNING_TEXT : TERMINAL_ROLE_ACCENT_TEXT};
    paint_gap(pages->writer);
    paint_plain_columns(pages->writer);
    paint_row(pages->writer, &(page_row){.id = MARKETPLACE_ROW,
                                         .label = PLUGINS_MARKETPLACE_LABEL,
                                         .cells = {standing},
                                         .about = is_wanted ? COMMAND_ABOUT : NULL,
                                         .keys = {{PAGE_ENTER, is_wanted ? COMMAND_KEY_LABEL : "add"}}});
}

/** Says in place of the plugins why they are not known. */
static void tell_unknown(const claude_pages *pages, page_texts *texts) {
    const spisor_program_answer *known = &pages->questions.known[QUESTION_PLUGINS];
    int has_failed = known->state == SPISOR_PROGRAM_ASKING_FAILED;
    paint_plain_columns(pages->writer);
    paint_row(pages->writer, &(page_row){.id = has_failed ? AGAIN_ROW : NULL,
                                         .label = claude_absence_said(pages, QUESTION_PLUGINS),
                                         .about = has_failed ? page_text_of_refusal(texts, known->refusal) : NULL,
                                         .keys = {{PAGE_ENTER, "ask again"}}});
}

static void tell(claude_pages *pages, page_texts *texts) {
    const terminal_writer *writer = pages->writer;
    const cJSON *plugins = page_answer(&pages->questions, QUESTION_PLUGINS);
    const cJSON *installed = member(plugins, "installed");
    const cJSON *offered = member(plugins, "offered");
    writer->title(writer->context, "Plugins of Claude Code", claude_asked_said(pages, texts, QUESTION_PLUGINS));
    if (plugins == NULL || pages->questions.known[QUESTION_PLUGINS].state == SPISOR_PROGRAM_ASKING_FAILED) {
        tell_unknown(pages, texts);
    } else {
        if (cJSON_GetArraySize(installed) + cJSON_GetArraySize(offered) == 0) {
            writer->text(writer->context, "No plugin is installed, and no marketplace offers one.", TERMINAL_ROLE_TEXT_MUTED);
        } else {
            writer->search(writer->context, "plugins");
        }
        tell_installed(pages, texts, installed);
        tell_offered(pages, texts, offered);
        tell_marketplace(pages, texts);
    }
    writer->key(writer->context, AGAIN_KEY, "ask again");
}

/* The keys. */

static int show_plugin(claude_pages *pages, const char *row) {
    spisor_memory_release(pages->shown_plugin);
    pages->shown_plugin = spisor_memory_duplicate_text(row);
    pages->writer->go(pages->writer->context, CLAUDE_PLUGIN_PAGE);
    return pages->shown_plugin != NULL;
}

/** Changes plugin as key says; what cannot be taken back alone is asked first. */
static int change_plugin(claude_pages *pages, const cJSON *plugin, const plugin_key *key) {
    if (!plugin_work_plan(pages, key->change, json_text(plugin, "id"), json_text(plugin, "scope"), json_text(plugin, "name"))) {
        return 0;
    }
    if (key->change != PLUGIN_REMOVE) {
        return plugin_work_start(pages, NULL);
    }
    pages->writer->go(pages->writer->context, REMOVE_PLUGIN_PAGE);
    return 1;
}

static int show_command(claude_pages *pages) {
    pages->writer->go(pages->writer->context, RUN_COMMAND_PAGE);
    return 1;
}

static int choose_plugin(claude_pages *pages, const cJSON *plugin, const char *row, const char *key) {
    if (strcmp(key, PAGE_ENTER) == 0) {
        return wants_command(pages, plugin) ? show_command(pages) : show_plugin(pages, row);
    }
    for (size_t index = 0; index < KEY_COUNT; index++) {
        if (strcmp(KEYS[index].key, key) == 0 && has_key(pages, plugin, &KEYS[index])) {
            return change_plugin(pages, plugin, &KEYS[index]);
        }
    }
    return 1;
}

static int chosen(claude_pages *pages, page_texts *texts, const char *row, const char *key) {
    const cJSON *plugin = plugin_of_row(pages, row);
    (void)texts;
    if (strcmp(key, AGAIN_KEY) == 0 || strcmp(row, AGAIN_ROW) == 0) {
        pages_read_again(pages);
        page_questions_ask_again(&pages->questions, OWN_PLUGINS_PAGE.asks);
    } else if (strcmp(row, MARKETPLACE_ROW) == 0 && pages->work.is_running) {
        pages_set_news(pages, CLAUDE_PLUGINS_PAGE, "One change at a time: wait until this one is done.", TERMINAL_ROLE_WARNING_TEXT);
    } else if (strcmp(row, MARKETPLACE_ROW) == 0 && plugin_work_wants_command(pages, NULL, NULL)) {
        return show_command(pages);
    } else if (strcmp(row, MARKETPLACE_ROW) == 0) {
        pages->writer->go(pages->writer->context, MARKETPLACE_PAGE);
    } else if (plugin != NULL) {
        return choose_plugin(pages, plugin, row, key);
    }
    return 1;
}

const own_page OWN_PLUGINS_PAGE = {CLAUDE_PLUGINS_PAGE, ASKS(QUESTION_VERSION) | ASKS(QUESTION_PLUGINS), tell, chosen, NULL, NULL};
