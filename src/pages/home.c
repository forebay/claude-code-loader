#include "pages/own.h"

#include <stdio.h>
#include <string.h>

#include "claude.h"
#include "model_words.h"
#include "now.h"
#include "pages/ago.h"
#include "pages/model_rows.h"
#include "pages/paint.h"
#include "start_settings.h"
#include "text.h"
#include "visible_text.h"

#define START_ROW "start"
#define CONTINUE_ROW "continue"
#define ADD_ROW "add"
#define CHOOSE_ROW "choose"
#define PROVIDERS_ROW "providers"
#define PLUGINS_ROW "plugins"
#define CONTINUE_KEY "c"
#define MODELS_KEY "m"
#define PROVIDERS_KEY "i"
#define PLUGINS_KEY "o"
#define AGAIN_KEY "r"
#define ASKING "asking"

static const char *label_of(const start_choice *choices, size_t count, const char *value) {
    for (size_t index = 0; index < count; index++) {
        if (strcmp(choices[index].value, value) == 0) {
            return choices[index].label;
        }
    }
    return value;
}

/** What a session starts with, as far as the user's settings say. */
static const char *start_said(const page_facts *facts, page_texts *texts) {
    const char *model = json_text(facts->start, "model");
    const char *mode = json_text(facts->start, "mode");
    int has_model = model != NULL && strcmp(model, START_MODELS[0].value) != 0;
    const char *with = has_model ? page_text_joined(texts, "with ", label_of(START_MODELS, START_MODEL_COUNT, model), NULL) : "";
    if (mode == NULL) {
        return has_model ? page_text_taken(texts, visible_text(with)) : "a new session in this folder";
    }
    const char *in = page_text_begun_small(texts, label_of(START_MODES, START_MODE_COUNT, mode));
    const char *said = page_text_joined(texts, with, has_model ? ", in " : "in ", in, " mode", NULL);
    return page_text_taken(texts, visible_text(said));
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
        if (strcmp(json_text(slot, "answeredBy"), "nobody") != 0) {
            return 0;
        }
    }
    return 1;
}

static void tell_place(const claude_pages *pages, page_texts *texts) {
    const page_facts *facts = &pages->facts;
    const char *login = facts->has_own_login ? ". Claude login: there." : ". Claude login: none.";
    pages->writer->text(pages->writer->context, page_text_joined(texts, facts->folder, login, NULL), TERMINAL_ROLE_TEXT_MUTED);
}

/** A row that starts Claude Code, or tells why that is refused. */
static void tell_start(const claude_pages *pages, page_texts *texts, const char *id, const char *label, const char *said,
                       const char *enter) {
    const cJSON *refusal = pages->facts.start_refusal;
    page_row row = {.id = id, .label = label, .cells = {{said, TERMINAL_ROLE_TEXT}}, .keys = {{PAGE_ENTER, enter}}};
    if (refusal != NULL) {
        row.cells[0] = (terminal_cell){pages->place->start_refusal == NULL ? "not possible with your settings" : "not possible here",
                                       TERMINAL_ROLE_WARNING_TEXT};
        row.about = page_text_of_refusal(texts, refusal);
        row.keys[0].label = "look again";
    }
    paint_row(pages->writer, &row);
}

/** The way to somebody who answers, where nobody does: a provider, or a model of those there are. */
static void tell_first_step(const claude_pages *pages) {
    int has_providers = pages->facts.provider_count > 0;
    page_row row = {.id = has_providers ? CHOOSE_ROW : ADD_ROW,
                    .label = has_providers ? "Choose a model" : "Add a provider",
                    .cells = {{"nobody answers " CLAUDE_LABEL " yet", TERMINAL_ROLE_WARNING_TEXT}},
                    .about = "With a Claude login nothing has to be chosen: start " CLAUDE_LABEL " and sign in there.",
                    .keys = {{PAGE_ENTER, has_providers ? "choose" : "add"}}};
    paint_row(pages->writer, &row);
}

static void tell_starts(const claude_pages *pages, page_texts *texts) {
    static const char *const COLUMNS[] = {"", ""};
    const page_facts *facts = &pages->facts;
    paint_columns(pages->writer, COLUMNS, 2, 2);
    if (is_unanswered(facts)) {
        tell_first_step(pages);
    }
    tell_start(pages, texts, START_ROW, "Start", start_said(facts, texts), "start");
    tell_start(pages, texts, CONTINUE_ROW, "Continue", continue_said(facts, texts), "continue");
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
    const char *answerer = model_row_answerer(slot, MODEL_LOGIN_LABEL);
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
    static const char *const COLUMNS[] = {CLAUDE_LABEL "'s models", "Answered by", ""};
    const page_facts *facts = &pages->facts;
    const cJSON *slot;
    paint_gap(pages->writer);
    paint_columns(pages->writer, COLUMNS, 3, 2);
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
        return ASKING;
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
    return page_text_joined(texts, count, ", " ASKING " ", cJSON_GetArrayItem(facts->asked_providers, 0)->valuestring, more, NULL);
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
    static const char *const COLUMNS[] = {"", ""};
    const page_facts *facts = &pages->facts;
    const char *about = facts->plugins_refusal == NULL ? NULL : page_text_of_refusal(texts, facts->plugins_refusal);
    int is_troubled = facts->plugins_refusal != NULL || facts->broken_plugin_count > 0;
    paint_gap(pages->writer);
    paint_columns(pages->writer, COLUMNS, 2, 2);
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
    static const terminal_key KEYS[] = {{CONTINUE_KEY, "continue"},
                                        {MODELS_KEY, "models"},
                                        {PROVIDERS_KEY, "providers"},
                                        {PLUGINS_KEY, "spisor plugins"},
                                        {AGAIN_KEY, "look again"}};
    for (size_t index = pages->facts.start_refusal == NULL ? 0 : 1; index < sizeof KEYS / sizeof *KEYS; index++) {
        pages->writer->key(pages->writer->context, KEYS[index].key, KEYS[index].label);
    }
}

static void tell(claude_pages *pages, page_texts *texts) {
    pages->writer->title(pages->writer->context, "", CLAUDE_LABEL);
    tell_place(pages, texts);
    tell_starts(pages, texts);
    tell_models(pages, texts);
    tell_others(pages, texts);
    tell_keys(pages);
}

/** Has Claude Code started with word, NULL for none, unless that is refused; then the files are looked at again. */
static int start(claude_pages *pages, const char *word) {
    if (pages->facts.start_refusal != NULL) {
        pages_read_again(pages);
        return 1;
    }
    cJSON *words = word == NULL ? cJSON_CreateArray() : cJSON_CreateStringArray(&word, 1);
    if (words == NULL) {
        return 0;
    }
    pages->place->start(pages->place->context, words);
    cJSON_Delete(words);
    return 1;
}

static int is_key(const char *row, const char *key, const char *id, const char *letter) {
    return (letter != NULL && strcmp(key, letter) == 0) || (strcmp(key, PAGE_ENTER) == 0 && strcmp(row, id) == 0);
}

/** The page row and key lead to; NULL for none. */
static const char *page_behind(const char *row, const char *key) {
    static const struct {
        const char *row;
        const char *key;
        const char *page;
    } WAYS[] = {{MODELS_PAGE, MODELS_KEY, MODELS_PAGE},
                {PROVIDERS_ROW, PROVIDERS_KEY, PROVIDER_PAGES "providers"},
                {PLUGINS_ROW, PLUGINS_KEY, PLUGIN_PAGES "plugins"},
                {CHOOSE_ROW, NULL, MODELS_PAGE},
                {ADD_ROW, NULL, PROVIDER_PAGES "add"}};
    for (size_t index = 0; index < sizeof WAYS / sizeof *WAYS; index++) {
        if (is_key(row, key, WAYS[index].row, WAYS[index].key)) {
            return WAYS[index].page;
        }
    }
    return strcmp(key, PAGE_ENTER) == 0 && is_model_row(row) ? MODELS_PAGE : NULL;
}

static int chosen(claude_pages *pages, page_texts *texts, const char *row, const char *key) {
    const char *page = page_behind(row, key);
    (void)texts;
    if (page != NULL) {
        snprintf(pages->stand, sizeof pages->stand, "%s", is_model_row(row) && strcmp(key, PAGE_ENTER) == 0 ? row : "");
        pages->writer->go(pages->writer->context, page);
        return 1;
    }
    if (is_key(row, key, START_ROW, NULL)) {
        return start(pages, NULL);
    }
    if (is_key(row, key, CONTINUE_ROW, CONTINUE_KEY)) {
        return start(pages, "--continue");
    }
    if (strcmp(key, AGAIN_KEY) == 0) {
        pages_read_again(pages);
    }
    return 1;
}

const own_page OWN_HOME_PAGE = {HOME_PAGE, tell, chosen};
