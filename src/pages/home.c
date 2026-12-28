#include "pages/own.h"

#include <stdio.h>
#include <string.h>

#include "claude.h"
#include "now.h"
#include "pages/ago.h"
#include "pages/claude_state.h"
#include "pages/limit_rows.h"
#include "pages/login_words.h"
#include "pages/model_rows.h"
#include "pages/paint.h"
#include "pages/plugin_rows.h"
#include "pages/server_rows.h"
#include "pages/session_rows.h"
#include "pages/settings_rows.h"
#include "text.h"
#include "visible_text.h"

#define START_ROW "start"
#define CONTINUE_ROW "continue"
#define ADD_ROW "add"
#define CHOOSE_ROW "choose"
#define PROVIDERS_ROW "providers"
#define PLUGINS_ROW "spisor-plugins"
#define CONTINUE_KEY "c"
#define MODELS_KEY "m"
#define PROVIDERS_KEY "i"
#define PLUGINS_KEY "o"
#define AGAIN_KEY "r"
#define APPLICATION_ROW "application"
#define SIGN_IN_ROW "sign-in"
#define SESSIONS_KEY "s"
#define CLAUDE_PLUGINS_KEY "p"
#define SERVERS_KEY "v"
#define AUTO_MODE_KEY "a"
#define LIMITS_KEY "l"
#define SETTINGS_KEY "t"
#define SIGN_IN_KEY "g"

/** What a session starts with, as far as the settings say. */
static const char *start_said(const page_facts *facts, page_texts *texts) {
    const char *model = start_value_here(facts, START_MODEL);
    const char *mode = start_value_here(facts, START_MODE);
    int has_model = model != NULL && strcmp(model, START_MODELS[0].value) != 0;
    const char *with = has_model ? page_text_joined(texts, "with ", start_label(texts, START_MODEL, model), NULL) : "";
    if (mode == NULL) {
        return has_model ? with : "a new session in this folder";
    }
    const char *in = page_text_begun_small(texts, start_label(texts, START_MODE, mode));
    return page_text_joined(texts, with, has_model ? ", in " : "in ", in, " mode", NULL);
}

static const char *continue_said(const page_facts *facts, page_texts *texts) {
    char ago[AGO_SIZE];
    const cJSON *seen_at = member(facts->last_session, "seenAt");
    const char *title = json_text(facts->last_session, "title");
    if (facts->last_session == NULL) {
        return "the last session of this folder, if there is one";
    }
    ago_said(ago, cJSON_IsNumber(seen_at) ? (int64_t)seen_at->valuedouble : 0, now_milliseconds());
    const char *name = title == NULL ? "the last session" : page_text_taken(texts, visible_text(title));
    return page_text_joined(texts, name, ", in this folder", cJSON_IsNumber(seen_at) ? ", " : NULL, ago, NULL);
}

/** Whether it is known that nobody answers for any tier. */
static int is_unanswered(const page_facts *facts) {
    const cJSON *slot;
    if (facts->choices == NULL || json_text(facts->choices, "doubt") != NULL || !facts->are_providers_read) {
        return 0;
    }
    cJSON_ArrayForEach(slot, member(facts->choices, "slots")) {
        if (is_model_row_unknown(facts, slot) || strcmp(json_text(slot, "answeredBy"), "nobody") != 0) {
            return 0;
        }
    }
    return 1;
}

static void tell_place(const claude_pages *pages, page_texts *texts) {
    pages->writer->text(pages->writer->context,
                        page_text_joined(texts, pages->facts.folder, ". ", claude_login_said(pages, texts), ".", NULL),
                        TERMINAL_ROLE_TEXT_MUTED);
}

static const char *places_said(const claude_pages *pages, page_texts *texts) {
    return page_text_taken(texts, claude_places_said(pages->place->session->environment));
}

/** The way to a Claude Code that can be used, where the vendor's own command is one. */
static void tell_application(const claude_pages *pages, page_texts *texts) {
    const cJSON *application = pages->questions.application;
    int is_missing = pages->facts.binary == NULL;
    if (!is_application_offered(pages)) {
        return;
    }
    const char *too_old = is_missing ? "" : page_text_joined(texts, json_text(application, "version"), " is too old", NULL);
    const char *needed = is_missing ? page_text_joined(texts, "It was not found ", places_said(pages, texts), ". ", NULL)
                                    : page_text_joined(texts, "cc needs ", json_text(application, "lowest"), " or later. ", NULL);
    paint_row(pages->writer, &(page_row){.id = APPLICATION_ROW,
                                         .label = is_missing ? "Install " CLAUDE_LABEL : "Update " CLAUDE_LABEL,
                                         .cells = {{is_missing ? "it is not on this computer" : too_old, TERMINAL_ROLE_WARNING_TEXT}},
                                         .about = page_text_joined(texts, needed, "You are shown the command of its vendor first.", NULL),
                                         .keys = {{PAGE_ENTER, "open"}}});
}

/** A row that starts Claude Code, or tells why that is refused. */
static void tell_start(const claude_pages *pages, page_texts *texts, const char *id, const char *label, const char *said,
                       const char *enter) {
    const cJSON *refusal = pages->facts.start_refusal;
    int is_of_settings = pages->place->start_refusal == NULL && pages->facts.binary != NULL;
    page_row row = {.id = id, .label = label, .cells = {{said, TERMINAL_ROLE_TEXT}}, .keys = {{PAGE_ENTER, enter}}};
    if (refusal != NULL) {
        int is_unknown = pages->place->start_refusal == NULL && pages->facts.search_refusal != NULL;
        row.cells[0] = (terminal_cell){is_of_settings ? "not possible with your settings"
                                       : is_unknown   ? "not known"
                                                      : "not possible here",
                                       TERMINAL_ROLE_WARNING_TEXT};
        row.about = page_text_of_refusal(texts, refusal);
        row.keys[0].label = "look again";
    }
    paint_row(pages->writer, &row);
}

/** The ways to somebody who answers, where nobody does: the login, and a provider or a model of those there are. */
static void tell_first_steps(const claude_pages *pages) {
    int has_providers = pages->facts.provider_count > 0;
    int can_sign_in = is_claude_signed_out(pages);
    page_row row = {.id = has_providers ? CHOOSE_ROW : ADD_ROW,
                    .label = has_providers ? "Choose a model" : "Add a provider",
                    .cells = {{can_sign_in ? NULL : "nobody answers yet", TERMINAL_ROLE_WARNING_TEXT}},
                    .keys = {{PAGE_ENTER, has_providers ? "choose" : "add"}}};
    if (can_sign_in) {
        paint_row(pages->writer, &(page_row){.id = SIGN_IN_ROW,
                                             .label = "Sign in to Claude",
                                             .cells = {{"nobody answers yet", TERMINAL_ROLE_WARNING_TEXT}},
                                             .about = "With a Claude login nothing has to be chosen.",
                                             .keys = {{PAGE_ENTER, "sign in"}}});
    }
    paint_row(pages->writer, &row);
}

/** @implNote Settings that cannot be read may be why nothing starts, so they stand beneath the starts then. */
static void tell_settings(const claude_pages *pages, page_texts *texts) {
    const cJSON *unread = unread_settings(&pages->facts);
    paint_row(pages->writer, &(page_row){.id = SETTINGS_PAGE,
                                         .label = "Settings",
                                         .cells = {settings_said(pages, texts)},
                                         .about = unread == NULL ? NULL : page_text_of_refusal(texts, unread),
                                         .keys = {{PAGE_ENTER, "open"}}});
}

static void tell_starts(const claude_pages *pages, page_texts *texts) {
    const page_facts *facts = &pages->facts;
    paint_plain_columns(pages->writer);
    tell_application(pages, texts);
    if (is_unanswered(facts) && login_service(facts, texts) == NULL) {
        tell_first_steps(pages);
    }
    tell_start(pages, texts, START_ROW, "Start", start_said(facts, texts), "start");
    tell_start(pages, texts, CONTINUE_ROW, "Continue", continue_said(facts, texts), "continue");
    if (unread_settings(facts) != NULL) {
        tell_settings(pages, texts);
    }
}

/** Which sessions want something of the user, nothing for none. */
static void tell_waiting(const claude_pages *pages, page_texts *texts) {
    static const page_column COLUMNS[] = {{"Waits for you", 0}, {"", 0}};
    int count = 0;
    const cJSON *session;
    cJSON_ArrayForEach(session, open_sessions(pages)) {
        const char *waits_for = session_waits_for(texts, session);
        const char *row = waits_for == NULL ? NULL : open_session_row(texts, session);
        if (row == NULL) {
            continue;
        }
        if (count++ == 0) {
            paint_gap(pages->writer);
            paint_columns(pages->writer, COLUMNS, 2);
        }
        const char *where = session_folder(pages, texts, session);
        paint_row(pages->writer, &(page_row){.id = row,
                                             .label = session_name(texts, session),
                                             .cells = {{page_text_joined(texts, waits_for, ", in ", where, NULL), TERMINAL_ROLE_WARNING_TEXT}},
                                             .keys = {{PAGE_ENTER, "go to it"}}});
    }
}

/** How many sessions are open, and how many of them in the background. */
static const char *sessions_said(const claude_pages *pages, page_texts *texts) {
    char open[32];
    char background[48] = "";
    int count = 0;
    int background_count = 0;
    const cJSON *session;
    if (open_sessions(pages) == NULL) {
        return claude_absence_said(pages, QUESTION_SESSIONS);
    }
    cJSON_ArrayForEach(session, open_sessions(pages)) {
        int is_background = cJSON_IsTrue(member(session, "isBackground"));
        background_count += is_background;
        count += !is_background;
    }
    snprintf(open, sizeof open, count == 0 ? "none open" : "%d open", count);
    if (background_count > 0) {
        snprintf(background, sizeof background, ", %d in the background", background_count);
    }
    return page_text_joined(texts, open, background, NULL);
}

/** Why question has no answer, NULL where it did not fail. */
static const char *failure_said(const claude_pages *pages, page_texts *texts, page_question question) {
    const claude_answer *known = &pages->questions.known[question];
    return known->state == CLAUDE_FAILED ? page_text_of_refusal(texts, known->refusal) : NULL;
}

static void tell_sessions(const claude_pages *pages, page_texts *texts) {
    const char *failure = failure_said(pages, texts, QUESTION_SESSIONS);
    paint_row(pages->writer, &(page_row){.id = SESSIONS_PAGE,
                                         .label = "Sessions",
                                         .cells = {{sessions_said(pages, texts), failure != NULL ? TERMINAL_ROLE_WARNING_TEXT
                                                                                                 : TERMINAL_ROLE_TEXT}},
                                         .about = failure,
                                         .keys = {{PAGE_ENTER, "open"}}});
}

/** What stands beside who answers slot: whose model it is, or which one is gone. */
static const char *beside_answer(const page_facts *facts, page_texts *texts, const cJSON *slot) {
    const char *gone = model_row_gone(slot);
    const char *provider = json_text(slot, "provider");
    int is_unchosen = cJSON_IsTrue(member(facts->choices, "isAnyChosen")) && cJSON_GetArraySize(member(slot, "stored")) == 0;
    if (gone != NULL) {
        return page_text_joined(texts, gone, " is not there any more", NULL);
    }
    if (json_text(facts->choices, "doubt") != NULL) {
        return "what you chose cannot be read";
    }
    return page_text_joined(texts, provider == NULL ? "" : "of ", provider == NULL ? "" : provider,
                            provider != NULL && is_unchosen ? ", " : "", is_unchosen ? "nothing chosen" : "", NULL);
}

static void tell_slot(const claude_pages *pages, page_texts *texts, const cJSON *slot) {
    int is_gone = model_row_gone(slot) != NULL;
    int is_answered = strcmp(json_text(slot, "answeredBy"), "nobody") != 0;
    int is_replaced = is_model_row_replaced(slot);
    const char *answerer = model_row_answerer(&pages->facts, slot, login_words(&pages->facts, texts).label);
    uint32_t role = is_answered && !is_replaced ? TERMINAL_ROLE_TEXT : TERMINAL_ROLE_WARNING_TEXT;
    uint32_t beside_role = is_gone ? TERMINAL_ROLE_WARNING_TEXT : TERMINAL_ROLE_TEXT_MUTED;
    paint_row(pages->writer, &(page_row){.id = model_row_id(texts, slot),
                                         .label = page_text_begun_large(texts, json_text(slot, "name")),
                                         .cells = {{is_replaced ? page_text_joined(texts, "gone, now ", answerer, NULL) : answerer, role},
                                                   {beside_answer(&pages->facts, texts, slot), beside_role}},
                                         .about = model_row_about(&pages->facts, texts, slot),
                                         .keys = {{PAGE_ENTER, "open"}}});
}

static void tell_models(const claude_pages *pages, page_texts *texts) {
    static const page_column COLUMNS[] = {{CLAUDE_LABEL "'s models", 0}, {"Answered by", 0}, {"", 1}};
    const page_facts *facts = &pages->facts;
    const cJSON *slot;
    paint_gap(pages->writer);
    paint_columns(pages->writer, COLUMNS, 3);
    cJSON_ArrayForEach(slot, member(facts->choices, "slots")) {
        tell_slot(pages, texts, slot);
    }
    if (facts->choices == NULL) {
        paint_row(pages->writer, &(page_row){.id = MODELS_PAGE,
                                             .label = "Models",
                                             .cells = {{"cannot be read", TERMINAL_ROLE_DANGER_TEXT}},
                                             .about = page_text_of_refusal(texts, facts->choices_refusal),
                                             .keys = {{PAGE_ENTER, "open"}}});
    }
}

/** How many providers are on, and which of them are still asked what they offer. */
static const char *providers_said(const page_facts *facts, page_texts *texts) {
    int asked = cJSON_GetArraySize(facts->asked_providers);
    char count[32];
    if (!facts->are_providers_read) {
        return PAGE_ASKING;
    }
    snprintf(count, sizeof count, "%d on", facts->provider_count);
    if (facts->provider_count == 0) {
        return "none yet";
    }
    if (asked == 0) {
        return page_text_joined(texts, count, NULL);
    }
    char more[32] = "";
    if (asked > 1) {
        snprintf(more, sizeof more, " and %d more", asked - 1);
    }
    return page_text_joined(texts, count, ", " PAGE_ASKING " ", cJSON_GetArrayItem(facts->asked_providers, 0)->valuestring, more, NULL);
}

static const char *plugins_said(const page_facts *facts, page_texts *texts) {
    char count[64];
    char broken[64] = "";
    if (facts->plugins_refusal != NULL) {
        return "cannot be read";
    }
    snprintf(count, sizeof count, "%d on", (int)facts->session.plugin_count);
    if (facts->broken_plugin_count > 0) {
        snprintf(broken, sizeof broken, ", %d with a problem", (int)facts->broken_plugin_count);
    }
    return page_text_joined(texts, count, broken, NULL);
}

static void tell_others(const claude_pages *pages, page_texts *texts) {
    const page_facts *facts = &pages->facts;
    const char *about = facts->plugins_refusal == NULL ? NULL : page_text_of_refusal(texts, facts->plugins_refusal);
    int is_troubled = facts->plugins_refusal != NULL || facts->broken_plugin_count > 0;
    paint_gap(pages->writer);
    paint_plain_columns(pages->writer);
    tell_sessions(pages, texts);
    paint_row(pages->writer, &(page_row){.id = CLAUDE_PLUGINS_PAGE,
                                         .label = "Plugins",
                                         .cells = {claude_plugins_said(pages, texts)},
                                         .about = failure_said(pages, texts, QUESTION_PLUGINS),
                                         .keys = {{PAGE_ENTER, "open"}}});
    paint_row(pages->writer, &(page_row){.id = SERVERS_PAGE,
                                         .label = "Servers",
                                         .cells = {servers_said(pages, texts)},
                                         .keys = {{PAGE_ENTER, "open"}}});
    paint_row(pages->writer, &(page_row){.id = AUTO_MODE_PAGE,
                                         .label = "Auto mode",
                                         .cells = {auto_mode_said(pages, texts)},
                                         .keys = {{PAGE_ENTER, "open"}}});
    if (unread_settings(facts) == NULL) {
        tell_settings(pages, texts);
    }
    paint_row(pages->writer, &(page_row){.id = PROVIDERS_ROW,
                                         .label = "Providers",
                                         .cells = {{providers_said(facts, texts), TERMINAL_ROLE_TEXT}},
                                         .keys = {{PAGE_ENTER, "open"}}});
    paint_row(pages->writer, &(page_row){.id = PLUGINS_ROW,
                                         .label = "spisor plugins",
                                         .cells = {{plugins_said(facts, texts), is_troubled ? TERMINAL_ROLE_WARNING_TEXT
                                                                                            : TERMINAL_ROLE_TEXT}},
                                         .about = about,
                                         .keys = {{PAGE_ENTER, "open"}}});
}

static void tell_keys(const claude_pages *pages) {
    int is_signed_in = page_login(&pages->facts).kind == LOGIN_CLAUDE;
    const struct {
        const char *key;
        const char *label;
        int is_there;
    } keys[] = {{CONTINUE_KEY, "continue", pages->facts.start_refusal == NULL},
                {MODELS_KEY, "models", 1},
                {SESSIONS_KEY, "sessions", 1},
                {CLAUDE_PLUGINS_KEY, "plugins", 1},
                {SERVERS_KEY, "servers", 1},
                {AUTO_MODE_KEY, "auto mode", 1},
                {LIMITS_KEY, "limits", 1},
                {SETTINGS_KEY, "settings", 1},
                {PROVIDERS_KEY, "providers", 1},
                {PLUGINS_KEY, "spisor plugins", 1},
                {SIGN_IN_KEY, is_signed_in ? "sign in anew" : "sign in", can_sign_in_to_claude(pages)},
                {AGAIN_KEY, "look again", 1}};
    for (size_t index = 0; index < sizeof keys / sizeof *keys; index++) {
        if (keys[index].is_there) {
            pages->writer->key(pages->writer->context, keys[index].key, keys[index].label);
        }
    }
}

/** Says beneath the page why Claude Code did not answer. */
static void tell_silence(const claude_pages *pages, page_texts *texts) {
    const char *why = claude_silence_said(pages, texts);
    if (why != NULL) {
        pages->writer->status(pages->writer->context, page_text_joined(texts, why, " You can start " CLAUDE_LABEL " anyway.", NULL),
                              TERMINAL_ROLE_WARNING_TEXT);
    }
}

static void tell(claude_pages *pages, page_texts *texts) {
    pages->writer->title(pages->writer->context, "", claude_version_said(pages, texts));
    tell_place(pages, texts);
    if (is_claude_login_paying(&pages->facts)) {
        tell_week(pages->writer, texts, &pages->facts.limits);
    }
    tell_starts(pages, texts);
    tell_waiting(pages, texts);
    tell_models(pages, texts);
    tell_others(pages, texts);
    tell_keys(pages);
    tell_silence(pages, texts);
}

static void look_again(claude_pages *pages) {
    pages_read_again(pages);
    page_questions_ask_again(&pages->questions, OWN_HOME_PAGE.asks);
}

/** Has Claude Code started with word, NULL for none, unless that is refused; then the files are looked at again. */
static int start(claude_pages *pages, const char *word) {
    if (pages->facts.start_refusal != NULL) {
        look_again(pages);
        return 1;
    }
    cJSON *words = word == NULL ? cJSON_CreateArray() : cJSON_CreateStringArray(&word, 1);
    if (words == NULL) {
        return 0;
    }
    pages->place->start(pages->place->context, words, NULL);
    cJSON_Delete(words);
    return 1;
}

static int is_key(const char *row, const char *key, const char *id, const char *letter) {
    return (letter != NULL && strcmp(key, letter) == 0) || (strcmp(key, PAGE_ENTER) == 0 && strcmp(row, id) == 0);
}

/** The page that has row too; NULL for none. */
static const char *page_of_row(const char *row) {
    return is_model_row(row) ? MODELS_PAGE : is_open_session_row(row) ? SESSIONS_PAGE : NULL;
}

/** The page row and key lead to; NULL for none. */
static const char *page_behind(const char *row, const char *key) {
    static const struct {
        const char *row;
        const char *key;
        const char *page;
    } WAYS[] = {{MODELS_PAGE, MODELS_KEY, MODELS_PAGE},
                {SESSIONS_PAGE, SESSIONS_KEY, SESSIONS_PAGE},
                {CLAUDE_PLUGINS_PAGE, CLAUDE_PLUGINS_KEY, CLAUDE_PLUGINS_PAGE},
                {SERVERS_PAGE, SERVERS_KEY, SERVERS_PAGE},
                {AUTO_MODE_PAGE, AUTO_MODE_KEY, AUTO_MODE_PAGE},
                {LIMITS_PAGE, LIMITS_KEY, LIMITS_PAGE},
                {SETTINGS_PAGE, SETTINGS_KEY, SETTINGS_PAGE},
                {PROVIDERS_ROW, PROVIDERS_KEY, PROVIDER_PAGES "providers"},
                {PLUGINS_ROW, PLUGINS_KEY, PLUGIN_PAGES "plugins"},
                {APPLICATION_ROW, NULL, APPLICATION_PAGE},
                {CHOOSE_ROW, NULL, MODELS_PAGE},
                {ADD_ROW, NULL, PROVIDER_PAGES "add"}};
    for (size_t index = 0; index < sizeof WAYS / sizeof *WAYS; index++) {
        if (is_key(row, key, WAYS[index].row, WAYS[index].key)) {
            return WAYS[index].page;
        }
    }
    return strcmp(key, PAGE_ENTER) == 0 ? page_of_row(row) : NULL;
}

static int chosen(claude_pages *pages, page_texts *texts, const char *row, const char *key) {
    const char *page = page_behind(row, key);
    if (page != NULL) {
        pages_stand(pages, strcmp(key, PAGE_ENTER) == 0 && page_of_row(row) != NULL ? row : "");
        pages->writer->go(pages->writer->context, page);
        return 1;
    }
    if (is_key(row, key, START_ROW, NULL)) {
        return start(pages, NULL);
    }
    if (is_key(row, key, CONTINUE_ROW, CONTINUE_KEY)) {
        return start(pages, "--continue");
    }
    if (is_key(row, key, SIGN_IN_ROW, SIGN_IN_KEY)) {
        if (sign_in_to_claude(pages, texts)) {
            pages_stand(pages, START_ROW);
            look_again(pages);
        }
    }
    if (strcmp(key, AGAIN_KEY) == 0) {
        look_again(pages);
    }
    return 1;
}

const own_page OWN_HOME_PAGE = {HOME_PAGE,
                               ASKS(QUESTION_VERSION) | ASKS(QUESTION_LOGIN) | ASKS(QUESTION_SESSIONS) | ASKS(QUESTION_PLUGINS),
                               tell, chosen, NULL, NULL};
