#include "pages/model_rows.h"

#include <string.h>

#include "claude.h"
#include "model_words.h"
#include "text.h"

#define SLOT_ROW "slot/"

const char *model_row_id(page_texts *texts, const cJSON *slot) {
    return page_text_joined(texts, SLOT_ROW, json_text(slot, "name"), NULL);
}

int is_model_row(const char *id) {
    return strncmp(id, SLOT_ROW, strlen(SLOT_ROW)) == 0;
}

const char *model_row_answerer(const cJSON *slot, const char *login) {
    const char *by = json_text(slot, "answeredBy");
    return strcmp(by, "model") == 0 ? json_text(slot, "answer") : strcmp(by, "login") == 0 ? login : "nobody";
}

const char *model_row_gone(const cJSON *slot) {
    const cJSON *entry;
    cJSON_ArrayForEach(entry, member(slot, "chain")) {
        if (strcmp(json_text(entry, "standing"), "gone") == 0) {
            return json_text(entry, "name");
        }
    }
    return NULL;
}

int is_model_row_replaced(const cJSON *slot) {
    const cJSON *entry;
    cJSON_ArrayForEach(entry, member(slot, "chain")) {
        const char *standing = json_text(entry, "standing");
        if (strcmp(standing, "gone") == 0 || strcmp(standing, "there") == 0) {
            return strcmp(standing, "gone") == 0;
        }
    }
    return 0;
}

/** What is said where nothing is known to be chosen for any slot: why that cannot be told, or who answers then. */
static const char *unchosen_about(const page_facts *facts, page_texts *texts, const cJSON *slot) {
    const char *doubt = json_text(facts->choices, "doubt");
    if (doubt != NULL) {
        return doubt;
    }
    if (strcmp(json_text(slot, "answeredBy"), "nobody") == 0) {
        return "Nothing is chosen, so nobody answers. Choose a model, or sign in to Claude.";
    }
    return page_text_joined(texts, "Nothing is chosen, so ", model_row_answerer(slot, MODEL_LOGIN_NAME), " answers each of them.", NULL);
}

const char *model_row_about(const page_facts *facts, page_texts *texts, const cJSON *slot) {
    int is_out_of_memory = 0;
    char *gone = model_gone_said(slot, &is_out_of_memory);
    if (gone != NULL || is_out_of_memory) {
        return page_text_taken(texts, gone);
    }
    if (!cJSON_IsTrue(member(facts->choices, "isAnyChosen"))) {
        return unchosen_about(facts, texts, slot);
    }
    int is_check = strcmp(json_text(slot, "name"), CLAUDE_CHECK_TIER) == 0;
    char *offer = is_check ? model_check_offer(facts->choices, facts->has_own_login, &is_out_of_memory) : NULL;
    return offer == NULL && !is_out_of_memory ? MODEL_CHANGE_ON_OPEN_WINDOWS : page_text_taken(texts, offer);
}
