#include "pages/own.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "auto_mode.h"
#include "claude.h"
#include "pages/claude_state.h"
#include "pages/login_words.h"
#include "pages/paint.h"
#include "pages/question.h"
#include "pages/settings_rows.h"
#include "spisor/definition.h"
#include "text.h"

#define RULE_PAGE "auto-mode/rule"
#define GIVE_PAGE "auto-mode/give"
#define OFFER_ROW "offer"
#define CHOOSE_ROW "choose"
#define RULES_ROW "rules"
#define RULE_ROW "rule/"
#define AGAIN_KEY "r"
#define GIVE_SONNET "Give Sonnet to "

/** The rules of one kind: their name in what CLAUDE_AUTO_MODE_QUESTION answers, and what becomes of what they are about. */
typedef struct rule_kind {
    const char *name;
    const char *said;
} rule_kind;

static const rule_kind KINDS[] = {{"allow", "Runs"}, {"softDeny", "Only when you asked for it"}, {"hardDeny", "Never"}};

/* Whom it asks. */

static int is_check_known(const page_facts *facts) {
    return facts->choices != NULL && json_text(facts->choices, "doubt") == NULL;
}

/** What auto_mode_check answers, login being the user's own. */
static cJSON *check_now(const page_facts *facts, const model_login *login) {
    return auto_mode_check(facts->choices, is_login_answering(facts) ? login : NULL);
}

/** Who answers check, what auto_mode_check answers, without a verb; NULL for nobody. */
static const char *asked_of(const cJSON *check, const model_login *login) {
    const char *by = json_text(check, "answeredBy");
    int is_model = by != NULL && strcmp(by, "model") == 0;
    int is_login = by != NULL && strcmp(by, "login") == 0;
    return is_model ? json_text(check, "name") : is_login ? login->name : NULL;
}

terminal_cell auto_mode_said(const claude_pages *pages, page_texts *texts) {
    const page_facts *facts = &pages->facts;
    if (cJSON_IsObject(facts->check_named)) {
        return (terminal_cell){"a variable names whom", TERMINAL_ROLE_TEXT};
    }
    if (!is_check_known(facts)) {
        return (terminal_cell){"not known", TERMINAL_ROLE_WARNING_TEXT};
    }
    model_login login = login_words(facts, texts);
    cJSON *check = check_now(facts, &login);
    const char *asked = asked_of(check, &login);
    texts->has_failed |= check == NULL;
    terminal_cell said = {is_login_unknown(facts) ? "not known" : "nobody to ask", TERMINAL_ROLE_WARNING_TEXT};
    if (asked != NULL) {
        said = (terminal_cell){page_text_joined(texts, "asks ", asked, NULL), TERMINAL_ROLE_TEXT};
    }
    cJSON_Delete(check);
    return said;
}

static void tell_unknown_check(const claude_pages *pages, page_texts *texts) {
    const page_facts *facts = &pages->facts;
    const char *why = facts->choices == NULL ? page_text_of_refusal(texts, facts->choices_refusal) : json_text(facts->choices, "doubt");
    pages->writer->text(pages->writer->context,
                        page_text_joined(texts, "Whom it asks is not known, since what you chose cannot be read. ", why, NULL),
                        TERMINAL_ROLE_WARNING_TEXT);
}

static void tell_ways(const claude_pages *pages, page_texts *texts, const cJSON *check, const model_login *login) {
    static const page_column COLUMNS[] = {{"", 0}};
    paint_gap(pages->writer);
    paint_columns(pages->writer, COLUMNS, 1);
    if (asked_of(check, login) == NULL) {
        paint_row(pages->writer, &(page_row){.id = CHOOSE_ROW,
                                             .label = "Choose who answers for Sonnet",
                                             .about = "Nobody answers for Sonnet, so nobody can check.",
                                             .keys = {{PAGE_ENTER, "models"}}});
    } else if (json_text(check, "offer") != NULL) {
        paint_row(pages->writer, &(page_row){.id = OFFER_ROW,
                                             .label = page_text_joined(texts, GIVE_SONNET, login->name, NULL),
                                             .about = "Parts of the conversation then go to Anthropic. If you do not, " CLAUDE_LABEL
                                                      " may ask you each time instead.",
                                             .keys = {{PAGE_ENTER, "choose"}}});
    }
}

/** Tells beside whom it asks who that is, answers standing behind it. */
static void tell_asked(const claude_pages *pages, terminal_cell asked, const char *answers) {
    static const page_column COLUMNS[] = {{"", 0}, {"", 0}, {"", 1}};
    paint_columns(pages->writer, COLUMNS, 3);
    paint_row(pages->writer, &(page_row){.label = "Asked", .cells = {asked, {answers, TERMINAL_ROLE_TEXT_MUTED}}});
}

/** Tells that it is not known whom it asks, and why. */
static void tell_not_known(const claude_pages *pages, const char *why) {
    tell_asked(pages, (terminal_cell){"not known", TERMINAL_ROLE_WARNING_TEXT}, NULL);
    pages->writer->text(pages->writer->context, why, TERMINAL_ROLE_TEXT_MUTED);
}

/** What the variable that names the model comes to. */
static const char *naming_said(const claude_pages *pages, page_texts *texts, const cJSON *named) {
    int is_of_check = strcmp(json_text(named, "variable"), CLAUDE_CHECK_VARIABLE) == 0;
    const char *model = page_text_visible(texts, json_text(named, "value"));
    return page_text_joined(texts, setter_said(pages, texts, named), " names ", model,
                            is_of_check ? ". " CLAUDE_LABEL " asks that model, unless Anthropic or your organization has it ask another. "
                                          "Who answers for it is not known here."
                                        : ". " CLAUDE_LABEL " asks that model where it can check, and else its own Sonnet. "
                                          "Which of them answers is not known here.",
                            NULL);
}

static void tell_check(const claude_pages *pages, page_texts *texts) {
    const page_facts *facts = &pages->facts;
    if (cJSON_IsObject(facts->check_named)) {
        tell_not_known(pages, naming_said(pages, texts, facts->check_named));
        return;
    }
    if (!is_check_known(facts)) {
        tell_unknown_check(pages, texts);
        return;
    }
    model_login login = login_words(facts, texts);
    cJSON *check = check_now(facts, &login);
    const char *asked = page_text_visible(texts, asked_of(check, &login));
    int is_anybody = asked[0] != '\0';
    texts->has_failed |= check == NULL;
    if (!is_anybody && is_login_unknown(facts)) {
        tell_not_known(pages, page_text_joined(texts, "Whether you have a Claude login cannot be read. ",
                                               page_text_of_refusal(texts, facts->unread_refusal), NULL));
        cJSON_Delete(check);
        return;
    }
    tell_asked(pages, (terminal_cell){is_anybody ? asked : "nobody", is_anybody ? TERMINAL_ROLE_TEXT : TERMINAL_ROLE_WARNING_TEXT},
               is_anybody ? "answers for Sonnet" : NULL);
    tell_ways(pages, texts, check, &login);
    cJSON_Delete(check);
}

/* The rules. */

static void tell_kind(const claude_pages *pages, page_texts *texts, const rule_kind *kind, const cJSON *rules) {
    char place[24];
    int index = 0;
    const cJSON *rule;
    snprintf(place, sizeof place, ", %d", cJSON_GetArraySize(rules));
    page_column columns[] = {{page_text_joined(texts, kind->said, place, NULL), 0}};
    paint_gap(pages->writer);
    paint_columns(pages->writer, columns, 1);
    cJSON_ArrayForEach(rule, rules) {
        snprintf(place, sizeof place, "/%d", index++);
        paint_row(pages->writer, &(page_row){.id = page_text_joined(texts, RULE_ROW, kind->name, place, NULL),
                                             .label = page_text_visible(texts, json_text(rule, "title")),
                                             .keys = {{PAGE_ENTER, "whole text"}}});
    }
}

/** What stands in place of rules that are not known. */
static void tell_no_rules(const claude_pages *pages, page_texts *texts) {
    const spisor_program_answer *known = &pages->questions.known[QUESTION_AUTO_MODE];
    const char *absence = claude_absence_said(pages, QUESTION_AUTO_MODE);
    int is_asking = strcmp(absence, PAGE_ASKING) == 0;
    paint_gap(pages->writer);
    paint_plain_columns(pages->writer);
    paint_row(pages->writer, &(page_row){.id = is_asking ? NULL : RULES_ROW,
                                         .label = "The rules",
                                         .cells = {{absence, is_asking ? TERMINAL_ROLE_TEXT_MUTED : TERMINAL_ROLE_WARNING_TEXT}},
                                         .about = known->state == SPISOR_PROGRAM_ASKING_FAILED
                                                      ? page_text_of_refusal(texts, known->refusal)
                                                      : NULL,
                                         .keys = {{PAGE_ENTER, "ask again"}}});
}

static void tell_rules(const claude_pages *pages, page_texts *texts) {
    const cJSON *rules = page_answer(&pages->questions, QUESTION_AUTO_MODE);
    if (rules == NULL) {
        tell_no_rules(pages, texts);
        return;
    }
    for (size_t index = 0; index < sizeof KINDS / sizeof *KINDS; index++) {
        tell_kind(pages, texts, &KINDS[index], member(rules, KINDS[index].name));
    }
    pages->writer->search(pages->writer->context, "rules");
}

static void tell(claude_pages *pages, page_texts *texts) {
    pages->writer->title(pages->writer->context, "Auto mode", claude_asked_said(pages, texts, QUESTION_AUTO_MODE));
    pages->writer->text(pages->writer->context, "Before " CLAUDE_LABEL " does something by itself, it has a model check it.",
                        TERMINAL_ROLE_TEXT_MUTED);
    tell_check(pages, texts);
    tell_rules(pages, texts);
    pages->writer->key(pages->writer->context, AGAIN_KEY, "ask again");
}

/* The keys. */

/** The rule row stands for, with its kind in *kind; NULL for none. */
static const cJSON *rule_of_row(const claude_pages *pages, const char *row, const rule_kind **kind) {
    size_t length = strlen(RULE_ROW);
    const cJSON *rules = page_answer(&pages->questions, QUESTION_AUTO_MODE);
    for (size_t index = 0; strncmp(row, RULE_ROW, length) == 0 && index < sizeof KINDS / sizeof *KINDS; index++) {
        size_t name = strlen(KINDS[index].name);
        if (strncmp(row + length, KINDS[index].name, name) == 0 && row[length + name] == '/') {
            *kind = &KINDS[index];
            return cJSON_GetArrayItem(member(rules, KINDS[index].name), atoi(row + length + name + 1));
        }
    }
    return NULL;
}

static int show_rule(claude_pages *pages, const char *row) {
    const rule_kind *kind = NULL;
    const cJSON *rule = rule_of_row(pages, row, &kind);
    if (rule == NULL) {
        return 1;
    }
    cJSON_Delete(pages->shown_rule);
    pages->shown_rule = cJSON_Duplicate(rule, 1);
    pages->shown_rule_kind = kind->said;
    pages->writer->go(pages->writer->context, RULE_PAGE);
    return pages->shown_rule != NULL;
}

static int chosen(claude_pages *pages, page_texts *texts, const char *row, const char *key) {
    (void)texts;
    if (strcmp(key, AGAIN_KEY) == 0 || strcmp(row, RULES_ROW) == 0) {
        pages_read_again(pages);
        page_questions_ask_again(&pages->questions, OWN_AUTO_MODE_PAGE.asks);
        return 1;
    }
    if (strcmp(row, CHOOSE_ROW) == 0) {
        models_stand_on(pages, CLAUDE_CHECK_TIER);
        pages->writer->go(pages->writer->context, MODELS_PAGE);
        return 1;
    }
    if (strcmp(row, OFFER_ROW) == 0) {
        pages->writer->go(pages->writer->context, GIVE_PAGE);
        return models_remember_slot(pages, CLAUDE_CHECK_TIER);
    }
    return show_rule(pages, row);
}

const own_page OWN_AUTO_MODE_PAGE = {AUTO_MODE_PAGE, ASKS(QUESTION_VERSION) | ASKS(QUESTION_AUTO_MODE), tell, chosen, NULL, NULL};

/* One rule. */

/** @implNote A rule of the user's own may have no title, and then all of it is told as its text. */
static void tell_rule(claude_pages *pages, page_texts *texts) {
    const terminal_writer *writer = pages->writer;
    const char *title = page_text_visible(texts, json_text(pages->shown_rule, "title"));
    const char *text = json_text(pages->shown_rule, "text");
    if (pages->shown_rule == NULL) {
        writer->back(writer->context);
        return;
    }
    writer->title(writer->context, text == NULL ? "A rule" : title, "");
    writer->text(writer->context, page_text_joined(texts, pages->shown_rule_kind, ".", NULL), TERMINAL_ROLE_TEXT_MUTED);
    writer->text(writer->context, text == NULL ? title : page_text_visible(texts, text), TERMINAL_ROLE_TEXT);
}

static int choose_nothing(claude_pages *pages, page_texts *texts, const char *row, const char *key) {
    (void)pages, (void)texts, (void)row, (void)key;
    return 1;
}

const own_page OWN_RULE_PAGE = {RULE_PAGE, ASKS(QUESTION_VERSION), tell_rule, choose_nothing, NULL, NULL};

/* The question before Sonnet goes to the login. */

static void tell_giving(claude_pages *pages, page_texts *texts) {
    runtime_pages_question question = SPISOR_INIT(runtime_pages_question);
    const char *login = login_words(&pages->facts, texts).name;
    question.title = page_text_joined(texts, GIVE_SONNET, login, "?", NULL);
    question.question = page_text_joined(texts, page_text_begun_large(texts, login), " then answers whatever " CLAUDE_LABEL
                                         " asks Sonnet, the check of auto mode too. Parts of the conversation then go to "
                                         "Anthropic.", NULL);
    page_ask(pages, texts, &question, "give it");
}

static int answer_giving(claude_pages *pages, page_texts *texts, const char *row, const char *key) {
    uint32_t reply = page_reply(pages, row, key);
    if (reply == RUNTIME_PAGES_ANSWER_NONE) {
        return 1;
    }
    int is_done = reply == RUNTIME_PAGES_ANSWER_NO || models_give_to_login(pages, texts, AUTO_MODE_PAGE);
    pages->writer->back(pages->writer->context);
    return is_done;
}

const own_page OWN_GIVE_SONNET_PAGE = {GIVE_PAGE, ASKS(QUESTION_VERSION), tell_giving, answer_giving, NULL, NULL};
