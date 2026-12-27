#include "pages/own.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "claude.h"
#include "model_words.h"
#include "pages/model_rows.h"
#include "pages/paint.h"
#include "spisor/allocation.h"
#include "spisor/definition.h"
#include "text.h"

#define TAKE_OUT_PAGE "models/take-out"
#define PLACE_ROW "place/"
#define AGAIN_ROW "again"
#define BEHIND_KEY "b"
#define LOGIN_KEY "l"
#define OUT_KEY "d"
#define AGAIN_KEY "r"

static const char *const NO_MEMORY = "Memory ran out, so nothing was changed. Close something else, then try again.";

static const cJSON *slot_named(const page_facts *facts, const char *name) {
    const cJSON *slot;
    cJSON_ArrayForEach(slot, member(facts->choices, "slots")) {
        if (strcmp(json_text(slot, "name"), name) == 0) {
            return slot;
        }
    }
    return NULL;
}

static int is_text(const cJSON *object, const char *name, const char *expected) {
    const char *text = json_text(object, name);
    return text != NULL && strcmp(text, expected) == 0;
}

/** What entry is called where the user's own login is called login. */
static const char *entry_name(const cJSON *entry, const char *login) {
    return cJSON_IsTrue(member(entry, "isOwnLogin")) ? login : json_text(entry, "name");
}

/* What the page says of the last change. */

/** @implNote News that cannot be kept for want of memory is that nothing is known to have changed. */
static void set_news(claude_pages *pages, const char *text, uint32_t role) {
    spisor_memory_release(pages->news);
    pages->news = text == NULL ? NULL : spisor_memory_duplicate_text(text);
    pages->news_role = role;
}

/* The place a page was opened for. */

void models_forget_place(claude_pages *pages) {
    cJSON_Delete(pages->asked.seen);
    spisor_memory_release(pages->asked.doubt);
    pages->asked = (slot_place){NULL, 0, NULL, NULL};
}

static const char *tier_name(const char *name) {
    for (size_t index = 0; index < CLAUDE_TIER_COUNT; index++) {
        if (strcmp(CLAUDE_TIERS[index].name, name) == 0) {
            return CLAUDE_TIERS[index].name;
        }
    }
    return NULL;
}

/** Remembers place at of slot as the page shows it now; 0 when memory runs out. */
static int remember_place(claude_pages *pages, const cJSON *slot, size_t at) {
    const char *doubt = json_text(pages->facts.choices, "doubt");
    models_forget_place(pages);
    pages->asked.slot = tier_name(json_text(slot, "name"));
    pages->asked.at = at;
    pages->asked.seen = cJSON_Duplicate(member(slot, "stored"), 1);
    pages->asked.doubt = doubt == NULL ? NULL : spisor_memory_duplicate_text(doubt);
    return pages->asked.slot != NULL && pages->asked.seen != NULL && (doubt == NULL || pages->asked.doubt != NULL);
}

static model_change change_to(const claude_pages *pages, const cJSON *entry) {
    const slot_place *asked = &pages->asked;
    return (model_change){asked->slot, asked->seen, asked->at, entry, asked->doubt};
}

/** Puts entry, NULL for nothing, at the place asked for and says on the page what came of it; 0 when memory runs out. */
static int change_place(claude_pages *pages, page_texts *texts, const cJSON *entry) {
    cJSON *refusal = NULL;
    model_place place = page_model_place(&pages->facts, pages->place);
    model_change change = change_to(pages, entry);
    cJSON *changed = pages->facts.choices == NULL ? NULL : change_models(&place, &change, &refusal);
    if (changed != NULL && !cJSON_IsTrue(member(changed, "isChanged"))) {
        set_news(pages, "What you chose was changed from elsewhere meanwhile, so nothing was changed here. "
                        "Look again, then choose.",
                 TERMINAL_ROLE_WARNING_TEXT);
    } else if (changed == NULL) {
        set_news(pages, refusal == NULL ? NO_MEMORY : page_text_of_refusal(texts, refusal), TERMINAL_ROLE_DANGER_TEXT);
    }
    int is_said = changed != NULL || pages->news != NULL;
    cJSON_Delete(changed);
    cJSON_Delete(refusal);
    models_forget_place(pages);
    pages_read_again(pages);
    return is_said;
}

static cJSON *chosen_entry(const forebay_pages_choice *choice) {
    cJSON *entry = cJSON_CreateObject();
    if (entry == NULL || cJSON_AddStringToObject(entry, "provider", choice->provider) == NULL ||
        cJSON_AddStringToObject(entry, "model", choice->model) == NULL ||
        cJSON_AddStringToObject(entry, "name", choice->name) == NULL) {
        cJSON_Delete(entry);
        return NULL;
    }
    return entry;
}

spisor_status models_take_choice(claude_pages *pages, const forebay_pages_choice *choice) {
    page_texts texts = {NULL, 0};
    if (pages->asked.slot == NULL || strcmp(pages->asked.slot, choice->question) != 0) {
        return SPISOR_REFUSED;
    }
    cJSON *entry = chosen_entry(choice);
    int is_taken = entry != NULL && change_place(pages, &texts, entry);
    cJSON_Delete(entry);
    page_texts_end(&texts);
    return is_taken ? SPISOR_OK : SPISOR_OUT_OF_MEMORY;
}

/* The rows. */

/** How entry stands: one that is there answers only where none before it does. */
static terminal_cell standing_of(const cJSON *entry, int is_one_before) {
    if (is_text(entry, "standing", "gone")) {
        return (terminal_cell){"not there any more", TERMINAL_ROLE_WARNING_TEXT};
    }
    if (is_text(entry, "standing", "unknown")) {
        return (terminal_cell){"asking", TERMINAL_ROLE_TEXT_MUTED};
    }
    return (terminal_cell){is_one_before ? "behind it" : "there", TERMINAL_ROLE_TEXT};
}

/** The keys of the row for place at of a slot's chain of count; `has_behind` where one more behind the chain is offered. */
static void name_keys(page_row *row, const cJSON *entry, int has_behind) {
    size_t count = 0;
    row->keys[count++] = (terminal_key){PAGE_ENTER, "choose"};
    if (has_behind) {
        row->keys[count++] = (terminal_key){BEHIND_KEY, "one behind it"};
    }
    if (!cJSON_IsTrue(member(entry, "isOwnLogin"))) {
        row->keys[count++] = (terminal_key){LOGIN_KEY, MODEL_LOGIN_LABEL};
    }
    if (entry != NULL) {
        row->keys[count] = (terminal_key){OUT_KEY, "take out"};
    }
}

static void tell_entry(const claude_pages *pages, page_texts *texts, const cJSON *slot, const cJSON *entry, int at,
                       int is_one_before) {
    char number[24];
    char place[24];
    snprintf(number, sizeof number, " %d ", at + 1);
    snprintf(place, sizeof place, "/%d", at);
    const char *provider = json_text(entry, "provider");
    page_row row = {.id = page_text_joined(texts, PLACE_ROW, json_text(slot, "name"), place, NULL),
                    .label = page_text_joined(texts, number, entry_name(entry, MODEL_LOGIN_LABEL), NULL),
                    .cells = {{provider == NULL ? "" : provider, TERMINAL_ROLE_TEXT}, standing_of(entry, is_one_before)},
                    .about = model_row_about(&pages->facts, texts, slot)};
    name_keys(&row, entry, entry->next == NULL);
    paint_row(pages->writer, &row);
}

static void tell_slot(const claude_pages *pages, page_texts *texts, const cJSON *slot) {
    int is_out_of_memory = 0;
    int is_one_before = 0;
    int at = 0;
    const cJSON *entry;
    const cJSON *chain = member(slot, "chain");
    uint32_t role = is_text(slot, "answeredBy", "nobody") ? TERMINAL_ROLE_WARNING_TEXT : TERMINAL_ROLE_TEXT;
    char *answer = model_answer_said(slot, &is_out_of_memory);
    page_row row = {.id = model_row_id(texts, slot),
                    .label = page_text_begun_large(texts, json_text(slot, "name")),
                    .cells = {{"", role}, {page_text_taken(texts, answer), role}},
                    .about = model_row_about(&pages->facts, texts, slot)};
    name_keys(&row, cJSON_GetArrayItem(chain, 0), cJSON_GetArraySize(chain) > 0);
    paint_row(pages->writer, &row);
    cJSON_ArrayForEach(entry, chain) {
        tell_entry(pages, texts, slot, entry, at++, is_one_before);
        is_one_before |= is_text(entry, "standing", "there");
    }
    if (at == 0 && cJSON_IsTrue(member(pages->facts.choices, "isAnyChosen"))) {
        paint_row(pages->writer, &(page_row){.label = " nothing chosen"});
    }
}

static void tell_slots(const claude_pages *pages, page_texts *texts) {
    static const char *const COLUMNS[] = {"Slot", "Of", "How it stands"};
    const char *doubt = json_text(pages->facts.choices, "doubt");
    const cJSON *slot;
    if (doubt != NULL) {
        pages->writer->text(pages->writer->context, doubt, TERMINAL_ROLE_WARNING_TEXT);
    }
    paint_columns(pages->writer, COLUMNS, 3, 1);
    cJSON_ArrayForEach(slot, member(pages->facts.choices, "slots")) {
        tell_slot(pages, texts, slot);
    }
}

static void tell_unreadable(const claude_pages *pages, page_texts *texts) {
    static const char *const COLUMNS[] = {""};
    const char *why = page_text_of_refusal(texts, pages->facts.choices_refusal);
    pages->writer->text(pages->writer->context, page_text_joined(texts, "What you chose cannot be read. ", why, NULL),
                        TERMINAL_ROLE_DANGER_TEXT);
    paint_columns(pages->writer, COLUMNS, 1, 1);
    paint_row(pages->writer, &(page_row){.id = AGAIN_ROW,
                                         .label = "Read it again",
                                         .about = "Nothing is changed while it is so.",
                                         .keys = {{PAGE_ENTER, "read again"}}});
}

static void tell(claude_pages *pages, page_texts *texts) {
    pages->writer->title(pages->writer->context, "Models", "");
    if (pages->facts.choices == NULL) {
        tell_unreadable(pages, texts);
    } else {
        tell_slots(pages, texts);
        pages->writer->key(pages->writer->context, AGAIN_KEY, "look again");
    }
    if (pages->news != NULL) {
        pages->writer->status(pages->writer->context, pages->news, pages->news_role);
    }
}

/* The keys. */

/** The slot row belongs to, with its place in *at, the first for the row that heads it; NULL for a row of no slot. */
static const cJSON *slot_of_row(const page_facts *facts, const char *row, size_t *at) {
    char name[64];
    *at = 0;
    int is_of_slot = is_model_row(row) || strncmp(row, PLACE_ROW, strlen(PLACE_ROW)) == 0;
    const char *rest = is_of_slot ? strchr(row, '/') : NULL;
    if (rest == NULL) {
        return NULL;
    }
    snprintf(name, sizeof name, "%s", rest + 1);
    char *place = strchr(name, '/');
    if (place != NULL) {
        *place = '\0';
        *at = (size_t)strtoul(place + 1, NULL, 10);
    }
    return slot_named(facts, name);
}

static int give_to_login(claude_pages *pages, page_texts *texts) {
    cJSON *login = model_own_login();
    int is_given = login != NULL && change_place(pages, texts, login);
    cJSON_Delete(login);
    return is_given;
}

/** What taking out the place asked for changes, NULL for nothing; *is_known is 0 where that cannot be told. */
static const char *change_of_taking_out(const claude_pages *pages, page_texts *texts, int *is_known) {
    int is_out_of_memory = 0;
    cJSON *refusal = NULL;
    model_place place = page_model_place(&pages->facts, pages->place);
    model_change change = change_to(pages, NULL);
    cJSON *after = model_choices_after(&place, &change, &refusal);
    char *said = after == NULL ? NULL : model_change_said(pages->facts.choices, after, &is_out_of_memory);
    const char *text = after == NULL ? NULL : page_text_if_any(texts, said, is_out_of_memory);
    *is_known = after != NULL && !is_out_of_memory;
    cJSON_Delete(after);
    cJSON_Delete(refusal);
    return text;
}

/** Takes the place asked for out, after a question where somebody else answers then. */
static int take_out(claude_pages *pages, page_texts *texts) {
    int is_known = 0;
    const char *changes = change_of_taking_out(pages, texts, &is_known);
    if (is_known && changes == NULL) {
        return change_place(pages, texts, NULL);
    }
    pages->writer->go(pages->writer->context, TAKE_OUT_PAGE);
    return 1;
}

/** Whether the row for place at of slot named key, as name_keys does. */
static int is_named(const cJSON *slot, size_t at, const char *key) {
    const cJSON *entry = cJSON_GetArrayItem(member(slot, "chain"), (int)at);
    if (strcmp(key, LOGIN_KEY) == 0) {
        return !cJSON_IsTrue(member(entry, "isOwnLogin"));
    }
    return entry != NULL || strcmp(key, PAGE_ENTER) == 0;
}

static int choose_for(claude_pages *pages, page_texts *texts, const cJSON *slot, size_t at, const char *key) {
    int is_behind = strcmp(key, BEHIND_KEY) == 0;
    size_t place = is_behind ? (size_t)cJSON_GetArraySize(member(slot, "chain")) : at;
    if (!is_named(slot, at, key)) {
        return 1;
    }
    if (!remember_place(pages, slot, place)) {
        return 0;
    }
    if (strcmp(key, LOGIN_KEY) == 0) {
        return give_to_login(pages, texts);
    }
    if (strcmp(key, OUT_KEY) == 0) {
        return take_out(pages, texts);
    }
    pages->writer->go(pages->writer->context, page_text_joined(texts, PROVIDER_PAGES "pick/", pages->asked.slot, NULL));
    return 1;
}

static int chosen(claude_pages *pages, page_texts *texts, const char *row, const char *key) {
    size_t at = 0;
    const cJSON *slot = slot_of_row(&pages->facts, row, &at);
    set_news(pages, NULL, TERMINAL_ROLE_TEXT);
    if (strcmp(key, AGAIN_KEY) == 0 || strcmp(row, AGAIN_ROW) == 0) {
        pages_read_again(pages);
        return 1;
    }
    return slot == NULL || choose_for(pages, texts, slot, at, key);
}

const own_page OWN_MODELS_PAGE = {MODELS_PAGE, tell, chosen};

/* The question before a model is taken out. */

static const cJSON *asked_entry(const claude_pages *pages) {
    const cJSON *slot = pages->asked.slot == NULL ? NULL : slot_named(&pages->facts, pages->asked.slot);
    return cJSON_GetArrayItem(member(slot, "chain"), (int)pages->asked.at);
}

/** @implNote The files may have been read anew since, and then the place may hold nothing; there is nothing to ask then. */
static void tell_taking_out(claude_pages *pages, page_texts *texts) {
    int is_known = 0;
    const cJSON *entry = asked_entry(pages);
    const runtime_pages_definition *questions = pages->place->plugin_pages;
    spisor_refusal why = SPISOR_INIT(spisor_refusal);
    runtime_pages_question question = SPISOR_INIT(runtime_pages_question);
    if (entry == NULL) {
        pages->writer->back(pages->writer->context);
        return;
    }
    const char *changes = change_of_taking_out(pages, texts, &is_known);
    question.title = page_text_joined(texts, "Take ", entry_name(entry, MODEL_LOGIN_NAME), " out?", NULL);
    question.question = changes != NULL ? changes : is_known ? "The same one answers then." : "Who answers then cannot be told.";
    spisor_status status = questions->ask(questions->context, pages->writer, &question, &why);
    if (status == SPISOR_OK) {
        status = questions->offer_answers(questions->context, pages->writer, "leave it", "take it out", &why);
    }
    texts->has_failed |= status != SPISOR_OK;
    questions->release_refusal(questions->context, &why);
}

static int answer_taking_out(claude_pages *pages, page_texts *texts, const char *row, const char *key) {
    const runtime_pages_definition *questions = pages->place->plugin_pages;
    uint32_t answer = RUNTIME_PAGES_ANSWER_NONE;
    if (questions->read_answer(questions->context, row, key, &answer) != SPISOR_OK || answer == RUNTIME_PAGES_ANSWER_NONE) {
        return 1;
    }
    int is_done = answer == RUNTIME_PAGES_ANSWER_NO || pages->asked.slot == NULL || change_place(pages, texts, NULL);
    pages->writer->back(pages->writer->context);
    return is_done;
}

const own_page OWN_TAKE_OUT_PAGE = {TAKE_OUT_PAGE, tell_taking_out, answer_taking_out};
