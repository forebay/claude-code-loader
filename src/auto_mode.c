#include "auto_mode.h"

#include <string.h>

#include "claude.h"
#include "cli/refusal.h"
#include "model_words.h"
#include "said.h"
#include "spisor/allocation.h"
#include "text.h"

#define AUTO_MODE_MILLISECONDS 30000

/** Where the title of rule ends, a colon that is in no brackets; the end of rule when it has none. */
static const char *title_end(const char *rule) {
    int depth = 0;
    for (const char *at = rule; *at != '\0'; at++) {
        depth += *at == '[';
        depth -= *at == ']' && depth > 0;
        if (depth == 0 && at[0] == ':' && at[1] == ' ') {
            return at;
        }
    }
    return rule + strlen(rule);
}

/** The title in the length bytes at rule, without what it adds in brackets and the marks around it; freed. */
static char *title_of(const char *rule, size_t length) {
    char *title = spisor_memory_allocate(length + 1);
    size_t written = 0;
    for (size_t index = 0; title != NULL && index < length && !(rule[index] == '[' && written > 0); index++) {
        if (rule[index] != '*') {
            title[written++] = rule[index];
        }
    }
    while (written > 0 && title[written - 1] == ' ') {
        written--;
    }
    if (title != NULL) {
        title[written] = '\0';
    }
    return title;
}

static cJSON *read_rule(const char *said) {
    const char *end = title_end(said);
    char *title = title_of(said, (size_t)(end - said));
    cJSON *rule = cJSON_CreateObject();
    int is_whole = title != NULL && rule != NULL && cJSON_AddStringToObject(rule, "title", title) != NULL &&
                   add_optional_text(rule, "text", *end == '\0' ? NULL : end + 2);
    spisor_memory_release(title);
    return whole_or_nothing(rule, is_whole);
}

static cJSON *read_rules(const cJSON *said) {
    cJSON *rules = cJSON_CreateArray();
    int is_whole = rules != NULL;
    const cJSON *rule;
    cJSON_ArrayForEach(rule, said) {
        is_whole = is_whole && (!cJSON_IsString(rule) || add_list_item(rules, read_rule(rule->valuestring)));
    }
    return whole_or_nothing(rules, is_whole);
}

static int has_rules(const cJSON *config) {
    return cJSON_IsArray(member(config, "allow")) && cJSON_IsArray(member(config, "soft_deny")) &&
           cJSON_IsArray(member(config, "hard_deny")) && cJSON_IsArray(member(config, "environment"));
}

static cJSON *read_auto_mode(const claude_place *place, const cli_quiet_answer *said, cJSON **refusal) {
    cJSON *config = said_json(said, "auto-mode config", refusal);
    (void)place;
    cJSON *rules = NULL;
    if (config != NULL && !has_rules(config)) {
        const char *message = "claude auto-mode config did not answer with the rules this loader knows";
        *refusal = cli_refusal(&message, 1, "update Claude Code, or this loader when Claude Code is newer");
    } else if (config != NULL) {
        rules = cJSON_CreateObject();
        rules = whole_or_nothing(
            rules, rules != NULL && add_new_item(rules, "allow", read_rules(member(config, "allow"))) &&
                       add_new_item(rules, "softDeny", read_rules(member(config, "soft_deny"))) &&
                       add_new_item(rules, "hardDeny", read_rules(member(config, "hard_deny"))) &&
                       add_new_item(rules, "environment", read_rules(member(config, "environment"))));
    }
    cJSON_Delete(config);
    return rules;
}

static const char *const WORDS[] = {"auto-mode", "config", NULL};

const claude_question CLAUDE_AUTO_MODE_QUESTION = {WORDS, AUTO_MODE_MILLISECONDS, read_auto_mode, 0};

static const cJSON *check_slot(const cJSON *choices) {
    const cJSON *slot;
    cJSON_ArrayForEach(slot, member(choices, "slots")) {
        if (strcmp(json_text(slot, "name"), CLAUDE_CHECK_TIER) == 0) {
            return slot;
        }
    }
    return NULL;
}

cJSON *auto_mode_check(const cJSON *choices, int has_own_login) {
    const cJSON *slot = check_slot(choices);
    int is_out_of_memory = 0;
    char *offer = model_check_offer(choices, has_own_login, &is_out_of_memory);
    cJSON *check = is_out_of_memory ? NULL : cJSON_CreateObject();
    int is_whole = check != NULL && add_text_or_null(check, "answeredBy", slot, "answeredBy") &&
                   add_text_or_null(check, "model", slot, "model") && add_text_or_null(check, "name", slot, "answer") &&
                   add_optional_text(check, "offer", offer);
    spisor_memory_release(offer);
    return whole_or_nothing(check, is_whole);
}
