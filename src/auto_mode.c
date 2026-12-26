#include "auto_mode.h"

#include <string.h>

#include "claude.h"
#include "cli/refusal.h"
#include "said.h"
#include "spisor/allocation.h"
#include "spisor/model_map.h"
#include "text.h"

#define AUTO_MODE_MILLISECONDS 30000
#define CHECK_TIER "sonnet"
#define DEFAULT_SLOT "default"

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

const claude_question CLAUDE_AUTO_MODE_QUESTION = {WORDS, AUTO_MODE_MILLISECONDS, read_auto_mode};

/** What map serves first for slot, whose name it may hold in any case; NULL for nothing. */
static const cJSON *first_of(const cJSON *map, const char *slot) {
    return spisor_model_map_primary(cJSON_IsObject(map) ? cJSON_GetObjectItem(map, slot) : NULL);
}

/** The first model the user chose for a tier; NULL for none. */
static const cJSON *model_of_a_tier(const cJSON *map) {
    for (size_t index = 0; index < CLAUDE_TIER_COUNT; index++) {
        const cJSON *entry = first_of(map, CLAUDE_TIERS[index].name);
        if (entry != NULL && !spisor_model_map_is_own_login(entry)) {
            return entry;
        }
    }
    return NULL;
}

cJSON *auto_mode_check(const cJSON *map) {
    const cJSON *chosen = first_of(map, CHECK_TIER);
    const cJSON *usual = first_of(map, DEFAULT_SLOT);
    const cJSON *entry = chosen != NULL ? chosen : usual != NULL ? usual : model_of_a_tier(map);
    int is_model = entry != NULL && !spisor_model_map_is_own_login(entry);
    const cJSON *named = is_model ? entry : NULL;
    cJSON *check = cJSON_CreateObject();
    int is_whole = check != NULL &&
                   cJSON_AddStringToObject(check, "answeredBy", is_model ? "model" : "login") != NULL &&
                   add_text_or_null(check, "model", named, "model") && add_text_or_null(check, "name", named, "name") &&
                   cJSON_AddBoolToObject(check, "offersLogin", is_model && chosen == NULL) != NULL;
    return whole_or_nothing(check, is_whole);
}
