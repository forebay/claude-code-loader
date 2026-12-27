#ifndef PAGES_FACTS_H
#define PAGES_FACTS_H

#include "model_choices.h"
#include "pages/claude_pages.h"

/** How Claude Code stands, as files alone tell it. What is NULL is not known, and the refusal beside it says why. */
typedef struct page_facts {
    /** Claude Code's path. Where it is NULL `start_refusal` says why. */
    char *binary;
    /** The user's folder with its branch, as they are told it. */
    char *folder;
    int has_own_login;
    /** Why a start would be refused, NULL when nothing speaks against one. */
    cJSON *start_refusal;
    /** What start_settings answers. */
    cJSON *start;
    cJSON *settings_refusal;
    /** What start_overruled and uncounted_settings answer, both NULL where the settings speak against a start. */
    cJSON *overruled;
    cJSON *uncounted;
    /** What claude_servers answers. */
    cJSON *servers;
    cJSON *servers_refusal;
    /** What sessions_seen answers, and the last one of the folder among them. */
    cJSON *seen;
    cJSON *seen_refusal;
    const cJSON *last_session;
    /** Holds `front_door` and what it points at. */
    runtime_ui_session_answer session;
    const runtime_config_plugin *front_door;
    size_t broken_plugin_count;
    cJSON *plugins_refusal;
    /** Whether it is known which connectors are on, how many are, and the ids of those that have not said what they offer. */
    int are_providers_read;
    int provider_count;
    cJSON *asked_providers;
    /** As model_place has them (model_choices.h). */
    cJSON *offered;
    /** What model_choices answers. */
    cJSON *choices;
    cJSON *choices_refusal;
} page_facts;

/** Reads them anew, with what providers say is on offer; 0 when memory runs out. For page_facts_end whatever comes back. */
int page_facts_read(page_facts *facts, const claude_pages_place *place, forebay_pages_handle *providers);

/** What the models are read from and written through, while facts holds. */
model_place page_model_place(const page_facts *facts, const claude_pages_place *place);

void page_facts_end(page_facts *facts, const claude_pages_place *place);

/** Whether both name one folder, by their letters alone. */
int is_same_folder(const char *one, const char *other);

/** path as the user of environment writes it, with ~ for their own folder, freed; NULL when memory runs out. */
char *shortened_path(const cJSON *environment, const char *path);

#endif
