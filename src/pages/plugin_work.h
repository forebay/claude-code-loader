#ifndef PAGES_PLUGIN_WORK_H
#define PAGES_PLUGIN_WORK_H

#include "pages/own.h"

/** @file The change of a plugin of Claude Code's: asked about, running beside whatever page is seen, and told once it ended. */

/** Remembers the change that may be started next, unless one runs; `name` is what the user sees it by. 0 when memory runs out. */
int plugin_work_plan(claude_pages *pages, plugin_change change, const char *id, const char *scope, const char *name);

/** Starts the planned change with the agreement the user gave to its marketplace's command, NULL for none; 0 as above. */
int plugin_work_start(claude_pages *pages, const char *agreement);

/** Forgets the planned change, or the one whose end was told. */
void plugin_work_forget(claude_pages *pages);

/** `updating...` for the plugin a change runs for, or for a new marketplace where id is NULL; NULL for any other. */
const char *plugin_work_said(const claude_pages *pages, page_texts *texts, const char *id, const char *scope);

/** Whether the marketplace of what is named as in plugin_work_said wants to run a command the user was not shown yet. */
int plugin_work_wants_command(const claude_pages *pages, const char *id, const char *scope);

/** `To update weather`, of the planned change. */
const char *plugin_work_purpose(const claude_pages *pages, page_texts *texts);

/** Has page tell how a change ended that ran, and the plugins asked for anew: 1 where one ended. */
int plugin_work_settle(claude_pages *pages, page_texts *texts, const char *page);

/** Once no page is seen any more: waits for a change that runs and says on stderr that it does and what came of it. */
void plugin_work_finish(claude_pages *pages, unsigned patience_milliseconds);

#endif
