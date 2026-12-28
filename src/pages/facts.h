#ifndef PAGES_FACTS_H
#define PAGES_FACTS_H

#include "usage_limits.h"
#include "login_method.h"
#include "model_choices.h"
#include "pages/claude_pages.h"

/** How Claude Code stands, as files alone tell it. What is NULL is not known, and the refusal beside it says why. */
typedef struct page_facts {
    /** Claude Code's path, NULL where it was not found and where the search was refused, which `search_refusal` then says. */
    char *binary;
    cJSON *search_refusal;
    /** The user's folder with its branch, as they are told it. */
    char *folder;
    /** What the files and the environment tell of one; where some settings cannot be read, 0 is not none (is_login_unknown). */
    int has_own_login;
    /** What login_methods_set answers, and what Claude Code said of its login, NULL while it did not. */
    cJSON *login_methods;
    cJSON *login_answer;
    /** Why a start would be refused, NULL when nothing speaks against one. */
    cJSON *start_refusal;
    /** What start_settings answers. */
    cJSON *start;
    cJSON *settings_refusal;
    /** Why not all that counts as settings here can be read, the state file among it; NULL when it can. */
    cJSON *unread_refusal;
    /** What start_overruled and uncounted_settings answer, both NULL where the settings speak against a start. */
    cJSON *overruled;
    cJSON *uncounted;
    /** What auto_mode_named answers. */
    cJSON *check_named;
    /** What claude_servers answers, and its entries, which hold keys. */
    cJSON *servers;
    cJSON *server_entries;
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
    /** What the front door keeps of the limits of the user's login (usage_limits.h). */
    usage_limits limits;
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

/**
 * Goes by what Claude Code says of its login, answer, NULL for nothing yet, and reads the models anew where that has others
 * answer them; 0 when memory runs out, and then the facts are to be read again.
 */
int page_facts_take_login(page_facts *facts, const claude_pages_place *place, const cJSON *answer);

/** What Claude Code signs in with, borrowed from facts. */
login_method page_login(const page_facts *facts);

/** Whether that, passed on by the front door, answers for the models given to the user's own login. */
int is_login_answering(const page_facts *facts);

/** Whether that is a Claude login, whose limits the user then uses. */
int is_claude_login_paying(const page_facts *facts);

/** What the models are read from and written through, while facts holds. */
model_place page_model_place(const page_facts *facts, const claude_pages_place *place);

void page_facts_end(page_facts *facts, const claude_pages_place *place);

/** Whether a login may stand in what cannot be read, as none was found in the rest. */
int is_login_unknown(const page_facts *facts);

/** Why the user's settings or others that count here cannot be read, NULL when they can. */
const cJSON *unread_settings(const page_facts *facts);

/** Whether both name one folder, by their letters alone. */
int is_same_folder(const char *one, const char *other);

/** path as the user of environment writes it, with ~ for their own folder, freed; NULL when memory runs out. */
char *shortened_path(const cJSON *environment, const char *path);

/** `on your PATH or at ~/.local/bin/claude`, where claude_find looks, freed; NULL when memory runs out. */
char *claude_places_said(const cJSON *environment);

#endif
