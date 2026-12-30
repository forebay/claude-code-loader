#include "pages/model_rows.h"

#include <string.h>

#include "claude.h"
#include "pages/login_words.h"
#include "text.h"

const char *model_row_id(page_texts *texts, const cJSON *slot) {
    return page_text_joined(texts, MODEL_SLOT_ROW, json_text(slot, "name"), NULL);
}

int is_model_row(const char *id) {
    return strncmp(id, MODEL_SLOT_ROW, strlen(MODEL_SLOT_ROW)) == 0;
}

int is_model_row_unknown(const page_facts *facts, const cJSON *slot) {
    return is_login_unknown(facts) && strcmp(json_text(slot, "answeredBy"), "nobody") == 0;
}

const char *model_row_answerer(const page_facts *facts, const cJSON *slot, const char *login) {
    const char *by = json_text(slot, "answeredBy");
    if (is_model_row_unknown(facts, slot)) {
        return MODEL_ROW_UNKNOWN;
    }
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
    if (is_model_row_unknown(facts, slot)) {
        return "Nothing is chosen, and whether you have a Claude login cannot be read.";
    }
    int is_nobody = strcmp(json_text(slot, "answeredBy"), "nobody") == 0;
    const char *service = login_service(facts, texts);
    if (is_nobody && service != NULL) {
        return page_text_joined(texts, CLAUDE_LABEL " asks ", service, " here, past cc, so nobody answers.", NULL);
    }
    if (is_nobody) {
        return "Nothing is chosen, so nobody answers. Choose a model, or sign in to Claude.";
    }
    const char *answerer = model_row_answerer(facts, slot, login_words(facts, texts).name);
    return page_text_joined(texts, "Nothing is chosen, so ", answerer, " answers each of them.", NULL);
}

const char *model_row_about(const page_facts *facts, page_texts *texts, const cJSON *slot) {
    int is_out_of_memory = 0;
    model_login login = login_words(facts, texts);
    char *gone = model_gone_said(slot, &login, &is_out_of_memory);
    if (gone != NULL || is_out_of_memory) {
        return page_text_taken(texts, gone);
    }
    if (!cJSON_IsTrue(member(facts->choices, "isAnyChosen"))) {
        return unchosen_about(facts, texts, slot);
    }
    int is_check = strcmp(json_text(slot, "name"), CLAUDE_CHECK_TIER) == 0;
    const model_login *offered = is_login_answering(facts) ? &login : NULL;
    char *offer = is_check ? model_check_offer(facts->choices, offered, &is_out_of_memory) : NULL;
    return offer == NULL && !is_out_of_memory ? MODEL_CHANGE_ON_OPEN_WINDOWS : page_text_taken(texts, offer);
}
