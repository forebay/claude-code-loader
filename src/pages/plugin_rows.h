#ifndef PAGES_PLUGIN_ROWS_H
#define PAGES_PLUGIN_ROWS_H

#include "pages/own.h"

/** @file The plugins of Claude Code's as rows, which their page, that of one plugin and the home page tell. */

#define CLAUDE_PLUGIN_PAGE "plugins/one"
#define REMOVE_PLUGIN_PAGE "plugins/remove"
#define RUN_COMMAND_PAGE "plugins/run"
#define MARKETPLACE_PAGE "plugins/marketplace"

/** The label of the row that adds a marketplace. */
#define PLUGINS_MARKETPLACE_LABEL "Add a marketplace"

/** What a row says whose marketplace wants to run a command, which Enter on it shows. */
#define PLUGINS_COMMAND_WANTED "wants to run a command"

/** The id of the row of plugin, an item of plugins.h's lists; NULL for one no key can name, since another has its id. */
const char *plugin_row(page_texts *texts, const cJSON *plugin);

/** The plugin row stands for, NULL for none. */
const cJSON *plugin_of_row(const claude_pages *pages, const char *row);

/** Whether plugin is installed, and not one on offer. */
int is_plugin_installed(const cJSON *plugin);

/** `on, with an error`, or what a change does with plugin now. */
terminal_cell plugin_standing(const claude_pages *pages, page_texts *texts, const cJSON *plugin);

/** `12 on, 1 with an error`, or what stands for that. */
terminal_cell claude_plugins_said(const claude_pages *pages, page_texts *texts);

#endif
