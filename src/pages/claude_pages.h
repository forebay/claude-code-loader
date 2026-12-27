#ifndef PAGES_CLAUDE_PAGES_H
#define PAGES_CLAUDE_PAGES_H

#include "cJSON.h"
#include "environment/session.h"
#include "forebay/pages.h"
#include "forebay/routing.h"
#include "runtime/config.h"
#include "runtime/pages.h"
#include "runtime/paths.h"
#include "runtime/places.h"
#include "runtime/processes.h"
#include "runtime/ui.h"

/** @file The pages `cc` shows: its own, those of the plugins from runtime, and those of the providers from forebay. */

#define HOME_PAGE "home"
#define MODELS_PAGE "models"
#define SESSIONS_PAGE "sessions"
#define CLAUDE_PLUGINS_PAGE "plugins"
#define SERVERS_PAGE "servers"
#define AUTO_MODE_PAGE "auto-mode"
#define SETTINGS_PAGE "settings"
#define LIMITS_PAGE "limits"
#define PLUGIN_PAGES "spisor/"
#define PROVIDER_PAGES "forebay/"

/** What the pages are made from, all of it borrowed until they are closed. */
typedef struct claude_pages_place {
    /** As a start of no arguments finds it, without a front door, and with no `folder` where the user's is gone. */
    const claude_session *session;
    /** Why nothing can be started here, whatever the settings say and with a Claude Code too; a {message, fix}, NULL for nothing. */
    const cJSON *start_refusal;
    /** The folder of the record of sessions (sessions_seen.h). */
    const char *record;
    /** The folder of the settings files of the sessions there are (session_file.h). */
    const char *session_files;
    const forebay_routing_definition *flow;
    const runtime_config_definition *config;
    const runtime_ui_definition *ui;
    const runtime_processes_definition *processes;
    const runtime_places_definition *places;
    const runtime_paths_definition *paths;
    const runtime_pages_definition *plugin_pages;
    const forebay_pages_definition *provider_pages;
    void *context;
    /** claude_find (find_claude.h), asked again whenever the files are read. */
    int (*find)(void *context, char **binary, cJSON **refusal);
    /**
     * Registers this loader in a Claude Code that the vendor's command has just brought (register.h), which may say something
     * in the terminal it is handed: 1, or 0 with *refusal set, or with it NULL when memory runs out.
     */
    int (*registers)(void *context, cJSON **refusal);
    /**
     * The user wants Claude Code started with words, an array of texts, in folder, NULL for theirs: the pages are to end, and
     * it starts after them.
     */
    void (*start)(void *context, const cJSON *words, const char *folder);
} claude_pages_place;

typedef struct claude_pages claude_pages;

/** Pages of place that are not in a terminal yet; NULL when memory runs out. */
claude_pages *claude_pages_make(const claude_pages_place *place);

/** What the terminal's `open` is given for them. */
const terminal_program *claude_pages_program(const claude_pages *pages);

/** Has them told with writer, which that answered: 1, or 0 with *refusal set, or with it NULL when memory runs out. */
int claude_pages_open(claude_pages *pages, const terminal_writer *writer, cJSON **refusal);

/**
 * Ends what they still have running and frees them, once the terminal's `run` is over and before it is closed; nothing for
 * NULL. A change of a plugin is waited for as long as told, which is said on stderr.
 */
void claude_pages_close(claude_pages *pages, unsigned patience_milliseconds);

#endif
