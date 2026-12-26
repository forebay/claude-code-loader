#include "asking.h"
#include "auto_mode.h"

/** @file The rules of auto mode as Claude Code 2.1.358 told them, two of each kind, and who answers its check. */

#define OWN "[{\"ownLogin\":true}]"
#define PEAR "[{\"provider\":\"orchard\",\"model\":\"pear-1\",\"name\":\"Pear\"}]"
#define PLUM "[{\"provider\":\"orchard\",\"model\":\"plum-1\"}]"
#define LOGIN "{\"answeredBy\":\"login\",\"model\":null,\"name\":null,\"offersLogin\":false}"
#define BY_PEAR(offers) "{\"answeredBy\":\"model\",\"model\":\"pear-1\",\"name\":\"Pear\",\"offersLogin\":" offers "}"

static void expect_title(const cJSON *rules, const char *kind, int index, const char *title, const char *text_start) {
    const cJSON *rule = cJSON_GetArrayItem(member(rules, kind), index);
    const char *text = json_text(rule, "text");
    check_text(json_text(rule, "title"), title, kind);
    CHECK(text != NULL && strncmp(text, text_start, strlen(text_start)) == 0);
}

static void the_rules_have_a_title_each(void) {
    asking_page page;
    open_page(&page, "auto-mode");
    answer_as_recorded(&page, "auto-mode-config.out", "auto-mode-config-two-of-each.json");
    claude_answer answer = answer_to(&page, &CLAUDE_AUTO_MODE_QUESTION, NULL);
    CHECK(answer.state == CLAUDE_ANSWERED);
    CHECK(cJSON_GetArraySize(member(answer.value, "softDeny")) == 2);
    expect_title(answer.value, "allow", 0, "Security Discussion", "Reading, discussing");
    expect_title(answer.value, "softDeny", 0, "Git Destructive", "A force-push");
    expect_title(answer.value, "hardDeny", 0, "Data Exfiltration", "Sensitive data");
    expect_title(answer.value, "environment", 0, "Organization", "None configured");
    claude_free_answer(&answer);
    write_text(page.folder, "auto-mode-config.out",
               "{\"allow\":[\"[any: kind] x\"],\"soft_deny\":[7],\"hard_deny\":[],\"environment\":[\"Our farm\"]}");
    answer = answer_to(&page, &CLAUDE_AUTO_MODE_QUESTION, NULL);
    expect_json(answer.value,
                "{\"allow\":[{\"title\":\"[any: kind] x\",\"text\":null}],\"softDeny\":[],\"hardDeny\":[],"
                "\"environment\":[{\"title\":\"Our farm\",\"text\":null}]}",
                "rules of one part");
    claude_free_answer(&answer);
    write_text(page.folder, "auto-mode-config.out", "{\"rules\":[]}");
    answer = answer_to(&page, &CLAUDE_AUTO_MODE_QUESTION, NULL);
    expect_failure(&answer, "did not answer with the rules", "another form");
    claude_free_answer(&answer);
    close_page(&page);
}

static void expect_check(const char *map, const char *expected) {
    cJSON *json = map == NULL ? NULL : cJSON_Parse(map);
    CHECK(map == NULL || json != NULL);
    cJSON *check = auto_mode_check(json);
    expect_json(check, expected, map == NULL ? "no map" : map);
    cJSON_Delete(check);
    cJSON_Delete(json);
}

static void who_answers_the_check_follows_the_map(void) {
    expect_check(NULL, LOGIN);
    expect_check("{}", LOGIN);
    expect_check("[]", LOGIN);
    expect_check("{\"opus\":" PEAR "}", BY_PEAR("true"));
    expect_check("{\"opus\":" PEAR ",\"sonnet\":[]}", BY_PEAR("true"));
    expect_check("{\"opus\":" PEAR ",\"sonnet\":" OWN "}", LOGIN);
    expect_check("{\"opus\":" PLUM ",\"Sonnet\":" PEAR "}", BY_PEAR("false"));
    expect_check("{\"opus\":" PLUM ",\"default\":" PEAR "}", BY_PEAR("true"));
    expect_check("{\"opus\":" PLUM ",\"default\":" OWN "}", LOGIN);
    expect_check("{\"opus\":" OWN "}", LOGIN);
    expect_check("{\"opus\":" OWN ",\"haiku\":" PEAR "}", BY_PEAR("true"));
    expect_check("{\"opus\":\"pear-1\"}", LOGIN);
}

int main(void) {
    the_rules_have_a_title_each();
    who_answers_the_check_follows_the_map();
    return check_summary("auto_mode_test");
}
