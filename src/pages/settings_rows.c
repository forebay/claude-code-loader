#include "pages/settings_rows.h"

#include <stdio.h>
#include <string.h>

#include "text.h"

static const char *name_of(start_setting setting) {
    return setting == START_MODEL ? "model" : "mode";
}

const char *start_value(const page_facts *facts, start_setting setting) {
    return json_text(facts->start, name_of(setting));
}

const cJSON *start_overruling(const page_facts *facts, start_setting setting) {
    const cJSON *overruling = member(facts->overruled, name_of(setting));
    return cJSON_IsObject(overruling) ? overruling : NULL;
}

const char *start_value_here(const page_facts *facts, start_setting setting) {
    const cJSON *overruling = start_overruling(facts, setting);
    if (overruling == NULL) {
        return start_value(facts, setting);
    }
    return cJSON_IsTrue(member(overruling, "isOff")) ? NULL : json_text(overruling, "value");
}

const start_choice *start_choice_of(start_setting setting, const char *value) {
    const start_choice *choices = setting == START_MODEL ? START_MODELS : START_MODES;
    size_t count = setting == START_MODEL ? START_MODEL_COUNT : START_MODE_COUNT;
    for (size_t index = 0; index < count; index++) {
        if (strcmp(choices[index].value, value) == 0) {
            return &choices[index];
        }
    }
    return NULL;
}

const char *start_label(page_texts *texts, start_setting setting, const char *value) {
    const start_choice *choice = start_choice_of(setting, value);
    return choice == NULL ? page_text_visible(texts, value) : choice->label;
}

static const char *file_said(const page_facts *facts, page_texts *texts) {
    const char *model = start_value(facts, START_MODEL);
    const char *mode = start_value(facts, START_MODE);
    if (model == NULL && mode == NULL) {
        return "Claude Code decides";
    }
    const char *named = model == NULL ? "" : start_label(texts, START_MODEL, model);
    const char *in = mode == NULL ? "" : page_text_begun_small(texts, start_label(texts, START_MODE, mode));
    return page_text_joined(texts, named, model != NULL && mode != NULL ? ", " : "", in, mode == NULL ? "" : " mode", NULL);
}

const char *path_said(const claude_pages *pages, page_texts *texts, const char *path) {
    return page_text_visible(texts, page_text_taken(texts, shortened_path(pages->place->session->environment, path)));
}

const char *setting_place(const claude_pages *pages, page_texts *texts, const cJSON *setter) {
    const char *file = json_text(setter, "file");
    return file == NULL                                    ? "your environment"
           : cJSON_IsTrue(member(setter, "isManaged")) ? "your organization's settings"
                                                           : path_said(pages, texts, file);
}

const char *setter_said(const claude_pages *pages, page_texts *texts, const cJSON *overruling) {
    const char *variable = json_text(overruling, "variable");
    return page_text_joined(texts, variable == NULL ? "" : variable, variable == NULL ? "" : " in ",
                            setting_place(pages, texts, overruling), NULL);
}

terminal_cell settings_said(const claude_pages *pages, page_texts *texts) {
    char count[48];
    const page_facts *facts = &pages->facts;
    int uncounted = cJSON_GetArraySize(facts->uncounted);
    int overruled = (start_overruling(facts, START_MODEL) != NULL) + (start_overruling(facts, START_MODE) != NULL);
    if (unread_settings(facts) != NULL) {
        return (terminal_cell){"cannot be read", TERMINAL_ROLE_DANGER_TEXT};
    }
    if (uncounted == 0 && overruled == 0) {
        return (terminal_cell){file_said(facts, texts), TERMINAL_ROLE_TEXT};
    }
    if (uncounted > 0) {
        snprintf(count, sizeof count, "%d %s not count in cc", uncounted, uncounted == 1 ? "does" : "do");
    } else {
        snprintf(count, sizeof count, "%d overruled here", overruled);
    }
    return (terminal_cell){page_text_joined(texts, count, NULL), TERMINAL_ROLE_WARNING_TEXT};
}
