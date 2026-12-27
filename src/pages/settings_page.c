#include "pages/settings_rows.h"

#include <stdio.h>
#include <string.h>

#include "claude.h"
#include "pages/paint.h"
#include "pages/question.h"
#include "spisor/allocation.h"
#include "spisor/definition.h"
#include "text.h"

#define MODEL_PAGE "settings/model"
#define MODE_PAGE "settings/mode"
#define BYPASS_PAGE "settings/bypass"
#define MODEL_ROW "model"
#define MODE_ROW "mode"
#define AGAIN_ROW "again"
#define UNSET_ROW "unset"
/** The row of a value this program has no name for. */
#define OWN_ROW "own"
#define VALUE_ROW "value/"
#define UNCOUNTED_ROW "uncounted/"
#define AGAIN_KEY "r"
#define UNSET_KEY "d"
#define UNSET_LABEL CLAUDE_LABEL " decides"

/* What is set. */

static void tell_setting(const claude_pages *pages, page_texts *texts, start_setting setting) {
    const char *value = start_value(&pages->facts, setting);
    int is_overruled = start_overruling(&pages->facts, setting) != NULL;
    paint_row(pages->writer, &(page_row){.id = setting == START_MODEL ? MODEL_ROW : MODE_ROW,
                                         .label = setting == START_MODEL ? "Model" : "Mode",
                                         .cells = {{value == NULL ? UNSET_LABEL : start_label(texts, setting, value),
                                                    is_overruled ? TERMINAL_ROLE_TEXT_MUTED : TERMINAL_ROLE_TEXT}},
                                         .about = is_overruled ? "What you choose is written to your file, but does not count here, "
                                                                 "as said below."
                                                               : "It counts for the next session. Open ones stay as they are.",
                                         .keys = {{PAGE_ENTER, "choose"},
                                                  {value == NULL ? NULL : UNSET_KEY, "let " CLAUDE_LABEL " decide"}}});
}

static const char *path_said(const claude_pages *pages, page_texts *texts, const char *path) {
    return page_text_visible(texts, page_text_taken(texts, shortened_path(pages->place->session->environment, path)));
}

/** What sets overruling, with the verb it goes with. */
static const char *overruler_said(const claude_pages *pages, page_texts *texts, const cJSON *overruling, const char *verb,
                                  const char *plural_verb) {
    const char *file = json_text(overruling, "file");
    const char *variable = json_text(overruling, "variable");
    int is_managed = cJSON_IsTrue(member(overruling, "isManaged"));
    const char *where = file == NULL ? "your environment"
                        : is_managed ? "your organization's settings"
                                     : path_said(pages, texts, file);
    return page_text_joined(texts, variable == NULL ? "" : variable, variable == NULL ? "" : " in ", where, " ",
                            is_managed && variable == NULL ? plural_verb : verb, NULL);
}

static void tell_overruling(const claude_pages *pages, page_texts *texts, start_setting setting) {
    const cJSON *overruling = start_overruling(&pages->facts, setting);
    if (overruling == NULL) {
        return;
    }
    const char *value = start_label(texts, setting, json_text(overruling, "value"));
    const char *what = setting == START_MODEL ? "model" : "mode";
    const char *said = cJSON_IsTrue(member(overruling, "isOff"))
                           ? page_text_joined(texts, "No session here starts in the mode ", value, ": ",
                                              overruler_said(pages, texts, overruling, "switches it off.", "switch it off."), NULL)
                           : page_text_joined(texts, "The ", what, " of a session here is ", value, ": ",
                                              overruler_said(pages, texts, overruling, "says so.", "say so."), NULL);
    pages->writer->text(pages->writer->context, said, TERMINAL_ROLE_WARNING_TEXT);
}

static void tell_uncounted_one(const claude_pages *pages, page_texts *texts, const cJSON *setting, int index) {
    char id[32];
    const char *file = path_said(pages, texts, json_text(setting, "file"));
    snprintf(id, sizeof id, UNCOUNTED_ROW "%d", index);
    paint_row(pages->writer, &(page_row){.id = page_text_joined(texts, id, NULL),
                                         .label = page_text_visible(texts, json_text(setting, "name")),
                                         .cells = {{file, TERMINAL_ROLE_TEXT_MUTED}, {json_text(setting, "instead"), TERMINAL_ROLE_TEXT}},
                                         .about = page_text_joined(texts, "In ", file, ". Nothing there is changed: it counts when "
                                                                   "you start " CLAUDE_BINARY " itself.", NULL),
                                         .keys = {{PAGE_ENTER, "read again"}}});
}

static void tell_uncounted_settings(const claude_pages *pages, page_texts *texts) {
    static const page_column COLUMNS[] = {{"Does not count in cc", 0}, {"Where it stands", 1}, {"In its place", 0}};
    int index = 0;
    const cJSON *setting;
    if (cJSON_GetArraySize(pages->facts.uncounted) == 0) {
        return;
    }
    paint_gap(pages->writer);
    paint_columns(pages->writer, COLUMNS, 3);
    cJSON_ArrayForEach(setting, pages->facts.uncounted) {
        tell_uncounted_one(pages, texts, setting, index++);
    }
}

static void tell_unreadable(const claude_pages *pages, page_texts *texts) {
    pages->writer->text(pages->writer->context, page_text_of_refusal(texts, pages->facts.settings_refusal),
                        TERMINAL_ROLE_DANGER_TEXT);
    paint_plain_columns(pages->writer);
    paint_row(pages->writer, &(page_row){.id = AGAIN_ROW,
                                         .label = "Read it again",
                                         .about = "Nothing is changed while it is so.",
                                         .keys = {{PAGE_ENTER, "read again"}}});
}

static void tell_settings(const claude_pages *pages, page_texts *texts) {
    const char *file = path_said(pages, texts, json_text(pages->facts.start, "file"));
    paint_plain_columns(pages->writer);
    tell_setting(pages, texts, START_MODEL);
    tell_setting(pages, texts, START_MODE);
    paint_gap(pages->writer);
    pages->writer->text(pages->writer->context,
                        page_text_joined(texts, "They stand in ", file, ", for every folder. "
                                         "A project's own settings may say otherwise.", NULL),
                        TERMINAL_ROLE_TEXT_MUTED);
    tell_overruling(pages, texts, START_MODEL);
    tell_overruling(pages, texts, START_MODE);
    tell_uncounted_settings(pages, texts);
}

static void tell(claude_pages *pages, page_texts *texts) {
    pages->writer->title(pages->writer->context, "Settings", "");
    if (pages->facts.start == NULL) {
        tell_unreadable(pages, texts);
    } else {
        tell_settings(pages, texts);
    }
    pages->writer->key(pages->writer->context, AGAIN_KEY, "read again");
}

/* The change. */

/**
 * Has the user's file say wanted, NULL for nothing, where it still says what the page showed, and the page of the settings
 * tell what came of it; 0 when memory runs out.
 */
static int change(claude_pages *pages, page_texts *texts, start_setting setting, const char *wanted) {
    cJSON *refusal = NULL;
    const char *seen = start_value(&pages->facts, setting);
    cJSON *answer = change_start_setting(pages->place->session->environment, setting, seen, wanted, &refusal);
    const char *now = json_text(member(answer, "settings"), setting == START_MODEL ? "model" : "mode");
    int is_as_wanted = now == NULL || wanted == NULL ? now == wanted : strcmp(now, wanted) == 0;
    if (refusal != NULL) {
        pages_set_refusal(pages, texts, SETTINGS_PAGE, refusal);
    } else if (answer != NULL && !cJSON_IsTrue(member(answer, "isChanged")) && !is_as_wanted) {
        pages_set_news(pages, SETTINGS_PAGE, "Not changed: by now the file says something else. Choose again.",
                       TERMINAL_ROLE_WARNING_TEXT);
    }
    int is_done = answer != NULL || refusal != NULL;
    pages_read_again(pages);
    cJSON_Delete(answer);
    cJSON_Delete(refusal);
    return is_done;
}

static int chosen(claude_pages *pages, page_texts *texts, const char *row, const char *key) {
    int is_model = strcmp(row, MODEL_ROW) == 0;
    int is_setting = is_model || strcmp(row, MODE_ROW) == 0;
    if (is_setting && strcmp(key, UNSET_KEY) == 0) {
        return change(pages, texts, is_model ? START_MODEL : START_MODE, NULL);
    }
    if (is_setting && strcmp(key, PAGE_ENTER) == 0) {
        pages->writer->go(pages->writer->context, is_model ? MODEL_PAGE : MODE_PAGE);
        return 1;
    }
    pages_read_again(pages);
    return 1;
}

const own_page OWN_SETTINGS_PAGE = {SETTINGS_PAGE, ASKS(QUESTION_VERSION), tell, chosen, NULL, NULL};

/* The choice. */

static const char *beside_choice(const char *value) {
    if (strcmp(value, CLAUDE_AUTO_MODE) == 0) {
        return "a model checks instead";
    }
    return strcmp(value, CLAUDE_BYPASS_MODE) == 0 ? "it asks for nothing" : NULL;
}

/** Tells each of count choices and answers the row of value among them, OWN_ROW for none. */
static const char *tell_choices(const claude_pages *pages, page_texts *texts, const start_choice *choices, size_t count,
                                const char *value) {
    const char *stand = OWN_ROW;
    for (size_t index = 0; index < count; index++) {
        const char *id = page_text_joined(texts, VALUE_ROW, choices[index].value, NULL);
        paint_row(pages->writer, &(page_row){.id = id,
                                             .label = choices[index].label,
                                             .cells = {{beside_choice(choices[index].value), TERMINAL_ROLE_TEXT_MUTED}},
                                             .about = strcmp(choices[index].value, CLAUDE_AUTO_MODE) == 0
                                                          ? "The page Auto mode says which model, and by which rules."
                                                          : NULL,
                                             .keys = {{PAGE_ENTER, "choose"}}});
        stand = value != NULL && strcmp(choices[index].value, value) == 0 ? id : stand;
    }
    return stand;
}

static void tell_choosing(claude_pages *pages, page_texts *texts, start_setting setting) {
    const char *value = start_value(&pages->facts, setting);
    const char *label = value == NULL ? UNSET_LABEL : start_label(texts, setting, value);
    if (pages->facts.start == NULL) {
        pages->writer->back(pages->writer->context);
        return;
    }
    pages->writer->title(pages->writer->context, setting == START_MODEL ? "Model" : "Mode",
                         page_text_joined(texts, "now ", label, NULL));
    paint_plain_columns(pages->writer);
    if (value != NULL && start_choice_of(setting, value) == NULL) {
        paint_row(pages->writer, &(page_row){.id = OWN_ROW, .label = label, .keys = {{PAGE_ENTER, "keep"}}});
    }
    paint_row(pages->writer, &(page_row){.id = UNSET_ROW, .label = UNSET_LABEL, .keys = {{PAGE_ENTER, "choose"}}});
    const char *stand = setting == START_MODEL ? tell_choices(pages, texts, START_MODELS, START_MODEL_COUNT, value)
                                               : tell_choices(pages, texts, START_MODES, START_MODE_COUNT, value);
    pages_stand(pages, value == NULL ? UNSET_ROW : stand);
}

static int take_choice(claude_pages *pages, page_texts *texts, start_setting setting, const char *row) {
    int is_value = strncmp(row, VALUE_ROW, strlen(VALUE_ROW)) == 0;
    const char *value = is_value ? row + strlen(VALUE_ROW) : NULL;
    const char *now = start_value(&pages->facts, setting);
    if (value != NULL && strcmp(value, CLAUDE_BYPASS_MODE) == 0 && (now == NULL || strcmp(now, value) != 0)) {
        pages->writer->go(pages->writer->context, BYPASS_PAGE);
        return 1;
    }
    pages->writer->back(pages->writer->context);
    return strcmp(row, OWN_ROW) == 0 || change(pages, texts, setting, value);
}

static void tell_models(claude_pages *pages, page_texts *texts) {
    tell_choosing(pages, texts, START_MODEL);
}

static void tell_modes(claude_pages *pages, page_texts *texts) {
    tell_choosing(pages, texts, START_MODE);
}

static int choose_model(claude_pages *pages, page_texts *texts, const char *row, const char *key) {
    (void)key;
    return take_choice(pages, texts, START_MODEL, row);
}

static int choose_mode(claude_pages *pages, page_texts *texts, const char *row, const char *key) {
    (void)key;
    return take_choice(pages, texts, START_MODE, row);
}

const own_page OWN_START_MODEL_PAGE = {MODEL_PAGE, ASKS(QUESTION_VERSION), tell_models, choose_model, NULL, NULL};
const own_page OWN_START_MODE_PAGE = {MODE_PAGE, ASKS(QUESTION_VERSION), tell_modes, choose_mode, NULL, NULL};

/* The question before nothing is asked any more. */

static void tell_bypass(claude_pages *pages, page_texts *texts) {
    runtime_pages_question question = SPISOR_INIT(runtime_pages_question);
    question.title = "Bypass permissions?";
    question.question = CLAUDE_LABEL " then asks for nothing at all before it does something, in every session "
                                     "that starts with your settings.";
    page_ask(pages, texts, &question, "ask for nothing");
}

static int answer_bypass(claude_pages *pages, page_texts *texts, const char *row, const char *key) {
    uint32_t reply = page_reply(pages, row, key);
    if (reply == RUNTIME_PAGES_ANSWER_YES) {
        pages->writer->go(pages->writer->context, SETTINGS_PAGE);
        return change(pages, texts, START_MODE, CLAUDE_BYPASS_MODE);
    }
    if (reply == RUNTIME_PAGES_ANSWER_NO) {
        pages->writer->back(pages->writer->context);
    }
    return 1;
}

const own_page OWN_BYPASS_PAGE = {BYPASS_PAGE, ASKS(QUESTION_VERSION), tell_bypass, answer_bypass, NULL, NULL};
