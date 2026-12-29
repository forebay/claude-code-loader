#include "auto_mode.h"

#include <string.h>

#include "claude.h"
#include "cli/refusal.h"
#include "environment/settings_layers.h"
#include "model_words.h"
#include "program/command_answer.h"
#include "said.h"
#include "spisor/allocation.h"
#include "text.h"

#define AUTO_MODE_MILLISECONDS 30000
#define ADDITION "[named+specifics"
#define BOLD_MARK "**"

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

/** How much of the length bytes at text is what Claude Code adds to a title of its own for the check; 0 for none. */
static size_t addition_length(const char *text, size_t length) {
    const char *end = memchr(text, ']', length);
    size_t name_length = strlen(ADDITION);
    int is_one = end != NULL && strncmp(text, ADDITION, name_length) == 0 &&
                 (text[name_length] == ']' || text[name_length] == ' ');
    return is_one ? (size_t)(end + 1 - text) : 0;
}

/** Removes both marks of every pair of `**` in title. */
static void remove_pairs(char *title) {
    char *first = strstr(title, BOLD_MARK);
    char *second = first == NULL ? NULL : strstr(first + strlen(BOLD_MARK), BOLD_MARK);
    while (second != NULL) {
        memmove(second, second + strlen(BOLD_MARK), strlen(second + strlen(BOLD_MARK)) + 1);
        memmove(first, first + strlen(BOLD_MARK), strlen(first + strlen(BOLD_MARK)) + 1);
        first = strstr(second - strlen(BOLD_MARK), BOLD_MARK);
        second = first == NULL ? NULL : strstr(first + strlen(BOLD_MARK), BOLD_MARK);
    }
}

/** The title in the length bytes at rule, without Claude Code's addition and the marks of bold text; freed. */
static char *title_of(const char *rule, size_t length) {
    char *title = spisor_memory_allocate(length + 1);
    size_t written = 0;
    for (size_t index = 0; title != NULL && index < length;) {
        size_t added = addition_length(rule + index, length - index);
        while (added > 0 && written > 0 && title[written - 1] == ' ') {
            written--;
        }
        if (added == 0) {
            title[written++] = rule[index];
        }
        index += added > 0 ? added : 1;
    }
    if (title != NULL) {
        title[written] = '\0';
        remove_pairs(title);
    }
    return title;
}

/** @implNote A rule without a title is the user's own, in whatever words and marks they chose. */
static cJSON *read_rule(const char *said) {
    const char *end = title_end(said);
    int has_title = *end != '\0';
    char *title = has_title ? title_of(said, (size_t)(end - said)) : spisor_memory_duplicate_text(said);
    cJSON *rule = cJSON_CreateObject();
    int is_whole = title != NULL && rule != NULL && cJSON_AddStringToObject(rule, "title", title) != NULL &&
                   add_optional_text(rule, "text", has_title ? end + 2 : NULL);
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

static cJSON *read_auto_mode(const spisor_program_asked_place *place, const cli_quiet_answer *said, cJSON **refusal) {
    cJSON *config = spisor_program_said_json(said, CLAUDE_BINARY " auto-mode config", refusal);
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

const spisor_program_question CLAUDE_AUTO_MODE_QUESTION = {WORDS, AUTO_MODE_MILLISECONDS, read_auto_mode, 0, 0};

static const cJSON *check_slot(const cJSON *choices) {
    const cJSON *slot;
    cJSON_ArrayForEach(slot, member(choices, "slots")) {
        if (strcmp(json_text(slot, "name"), CLAUDE_CHECK_TIER) == 0) {
            return slot;
        }
    }
    return NULL;
}

cJSON *auto_mode_check(const cJSON *choices, const model_login *login) {
    const cJSON *slot = check_slot(choices);
    int is_out_of_memory = 0;
    char *offer = model_check_offer(choices, login, &is_out_of_memory);
    cJSON *check = is_out_of_memory ? NULL : cJSON_CreateObject();
    int is_whole = check != NULL && add_text_or_null(check, "answeredBy", slot, "answeredBy") &&
                   add_text_or_null(check, "model", slot, "model") && add_text_or_null(check, "name", slot, "answer") &&
                   add_optional_text(check, "offer", offer);
    spisor_memory_release(offer);
    return whole_or_nothing(check, is_whole);
}

/** Whether model is a Sonnet of Claude Code's own, whom whoever answers for Sonnet answers for. */
static int is_own_sonnet(const char *model) {
    return strcmp(model, CLAUDE_CHECK_TIER) == 0 ||
           (strncmp(model, CLAUDE_OWN_MODELS, strlen(CLAUDE_OWN_MODELS)) == 0 && strstr(model, CLAUDE_CHECK_TIER) != NULL);
}

cJSON *auto_mode_named(const cJSON *environment, const cJSON *layers) {
    static const char *const VARIABLES[] = {CLAUDE_CHECK_VARIABLE, CLAUDE_CHECK_TIER_VARIABLE};
    const cJSON *setter = NULL;
    const char *variable = VARIABLES[0];
    const char *model = variable_in_force(environment, layers, variable, &setter);
    if (model == NULL) {
        variable = VARIABLES[1];
        model = variable_in_force(environment, layers, variable, &setter);
    }
    if (model == NULL || is_own_sonnet(model)) {
        return cJSON_CreateNull();
    }
    cJSON *named = cJSON_CreateObject();
    return whole_or_nothing(named, named != NULL && cJSON_AddStringToObject(named, "value", model) != NULL &&
                                       add_setter(named, variable, setter));
}
