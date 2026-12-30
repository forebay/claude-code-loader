#include "model_words.h"

#include <ctype.h>
#include <string.h>

#include "claude.h"
#include "spisor/allocation.h"
#include "text.h"

#define NOBODY "nobody"

const model_login MODEL_CLAUDE_LOGIN = {"Claude login", "your Claude login"};

const char MODEL_CHANGE_ON_OPEN_WINDOWS[] =
    "An open window follows with its next prompt. The new name and the new model's size show only in a new window, and a window "
    "that was opened without a login of your own needs a new one to use it. Shorten a long conversation with "
    "/compact before you choose a smaller model.";

static char *said(const char *const *parts, size_t count, int *is_out_of_memory) {
    char *text = spisor_joined_text(parts, count);
    *is_out_of_memory |= text == NULL;
    return text;
}

static int is_text(const cJSON *object, const char *name, const char *expected) {
    const char *text = json_text(object, name);
    return text != NULL && strcmp(text, expected) == 0;
}

static const char *entry_name(const cJSON *entry, const model_login *login) {
    return cJSON_IsTrue(member(entry, "isOwnLogin")) ? login->name : json_text(entry, "name");
}

static const char *answerer(const cJSON *slot, const model_login *login) {
    return is_text(slot, "answeredBy", "model") ? json_text(slot, "answer")
           : is_text(slot, "answeredBy", "login") ? login->name
                                                  : NOBODY;
}

static int is_answered(const cJSON *slot) {
    return !is_text(slot, "answeredBy", NOBODY);
}

char *model_entry_said(const cJSON *entry, const model_login *login, int *is_out_of_memory) {
    const char *parts[] = {entry_name(entry, login), is_text(entry, "standing", "gone") ? " (not there any more)" : ""};
    return said(parts, 2, is_out_of_memory);
}

char *model_answer_said(const cJSON *slot, const model_login *login, int *is_out_of_memory) {
    const char *parts[] = {is_text(slot, "answeredBy", "login") ? login->label : answerer(slot, login), " answers"};
    return said(parts, 2, is_out_of_memory);
}

static const cJSON *first_gone(const cJSON *slot) {
    const cJSON *entry;
    cJSON_ArrayForEach(entry, member(slot, "chain")) {
        if (is_text(entry, "standing", "gone")) {
            return entry;
        }
    }
    return NULL;
}

/** Whether entry, one of slot's chain, is who answers it. */
static int is_answerer(const cJSON *slot, const cJSON *entry) {
    return cJSON_IsTrue(member(entry, "isOwnLogin"))
               ? is_text(slot, "answeredBy", "login")
               : is_text(slot, "answeredBy", "model") && is_text(entry, "provider", json_text(slot, "provider")) &&
                     is_text(entry, "model", json_text(slot, "model"));
}

/** Whether what answers slot stands behind gone in its chain, and so answers because that is gone. */
static int is_answered_behind(const cJSON *slot, const cJSON *gone) {
    for (const cJSON *entry = gone->next; entry != NULL; entry = entry->next) {
        if (is_answerer(slot, entry)) {
            return 1;
        }
    }
    return 0;
}

char *model_gone_said(const cJSON *slot, const model_login *login, int *is_out_of_memory) {
    const cJSON *gone = first_gone(slot);
    if (gone == NULL) {
        return NULL;
    }
    const char *name = entry_name(gone, login);
    if (!is_answered(slot)) {
        const char *parts[] = {name, " is not there any more, so " NOBODY " answers. No other model takes its place by itself: "
                               "choose one, or ", login->name, "."};
        return said(parts, 4, is_out_of_memory);
    }
    const char *parts[] = {name, " is not there any more", is_answered_behind(slot, gone) ? ", so " : ". It stands behind ",
                           answerer(slot, login),
                           is_answered_behind(slot, gone) ? " answers, which you put behind it." : ", which answers."};
    return said(parts, 5, is_out_of_memory);
}

static const cJSON *slot_at(const cJSON *choices, int index) {
    return cJSON_GetArrayItem(member(choices, "slots"), index);
}

static int is_same_member(const cJSON *one, const cJSON *other, const char *name) {
    return cJSON_Compare(member(one, name), member(other, name), 1);
}

static int is_answered_alike(const cJSON *one, const cJSON *other) {
    return is_same_member(one, other, "answeredBy") && is_same_member(one, other, "provider") &&
           is_same_member(one, other, "model");
}

/** Whether the change has the tier at index answered by somebody else, and no tier before it by the same one. */
static int is_first_of_change(const cJSON *before, const cJSON *after, int index) {
    if (is_answered_alike(slot_at(before, index), slot_at(after, index))) {
        return 0;
    }
    for (int earlier = 0; earlier < index; earlier++) {
        if (!is_answered_alike(slot_at(before, earlier), slot_at(after, earlier)) &&
            is_answered_alike(slot_at(after, earlier), slot_at(after, index))) {
            return 0;
        }
    }
    return 1;
}

static char *capitalised(const char *name) {
    char *text = spisor_memory_duplicate_text(name);
    if (text != NULL) {
        text[0] = (char)toupper((unsigned char)text[0]);
    }
    return text;
}

/** The names of the tiers that go over to who answers the one at index, `Opus, Sonnet and Fable`; NULL when memory runs out. */
static char *tiers_that_go_along(const cJSON *before, const cJSON *after, int index) {
    int going[CLAUDE_TIER_COUNT];
    int count = 0;
    char *listed = spisor_memory_duplicate_text("");
    for (int other = index; other < cJSON_GetArraySize(member(after, "slots")) && other < CLAUDE_TIER_COUNT; other++) {
        if (!is_answered_alike(slot_at(before, other), slot_at(after, other)) &&
            is_answered_alike(slot_at(after, other), slot_at(after, index))) {
            going[count++] = other;
        }
    }
    for (int at = 0; listed != NULL && at < count; at++) {
        char *name = capitalised(json_text(slot_at(after, going[at]), "name"));
        const char *parts[] = {listed, at == 0 ? "" : at == count - 1 ? " and " : ", ", name == NULL ? "" : name};
        char *longer = name == NULL ? NULL : spisor_joined_text(parts, 3);
        spisor_memory_release(listed);
        spisor_memory_release(name);
        listed = longer;
    }
    return listed;
}

/** text, which is freed, with the sentence on who answers the tier at index after it; NULL when memory runs out. */
static char *with_change(char *text, const cJSON *before, const cJSON *after, const model_login *login, int index) {
    char *tiers = tiers_that_go_along(before, after, index);
    const char *parts[] = {text, text[0] == '\0' ? "" : " ", tiers, ": ",
                           answerer(slot_at(after, index), login), " answers then."};
    char *longer = tiers == NULL ? NULL : spisor_joined_text(parts, 6);
    spisor_memory_release(tiers);
    spisor_memory_release(text);
    return longer;
}

/** What is said once nothing is chosen any more. */
static char *last_one_said(const cJSON *after, const model_login *login, int *is_out_of_memory) {
    const cJSON *slot = slot_at(after, 0);
    const char *parts[] = {"No model is chosen then, so ", answerer(slot, login), " answers",
                           is_answered(slot) ? "." : " until you choose one or sign in to Claude."};
    return said(parts, 4, is_out_of_memory);
}

char *model_change_said(const cJSON *before, const cJSON *after, const model_login *login, int *is_out_of_memory) {
    if (cJSON_IsTrue(member(before, "isAnyChosen")) && !cJSON_IsTrue(member(after, "isAnyChosen"))) {
        return last_one_said(after, login, is_out_of_memory);
    }
    char *text = spisor_memory_duplicate_text("");
    for (int index = 0; text != NULL && index < cJSON_GetArraySize(member(after, "slots")); index++) {
        if (is_first_of_change(before, after, index)) {
            text = with_change(text, before, after, login, index);
        }
    }
    *is_out_of_memory |= text == NULL;
    if (text != NULL && text[0] == '\0') {
        spisor_memory_release(text);
        return NULL;
    }
    return text;
}

char *model_check_offer(const cJSON *choices, const model_login *login, int *is_out_of_memory) {
    const cJSON *slot;
    cJSON_ArrayForEach(slot, member(choices, "slots")) {
        if (login != NULL && is_text(slot, "name", CLAUDE_CHECK_TIER) && cJSON_GetArraySize(member(slot, "stored")) == 0 &&
            is_text(slot, "answeredBy", "model")) {
            const char *parts[] = {"In auto mode Claude Code has Sonnet check what it is about to do, and ",
                                   answerer(slot, login),
                                   " answers for Sonnet now. You can give Sonnet to ", login->name,
                                   ": parts of the conversation then go to Anthropic. If you do not, Claude Code may ask you each "
                                   "time instead."};
            return said(parts, 5, is_out_of_memory);
        }
    }
    return NULL;
}
