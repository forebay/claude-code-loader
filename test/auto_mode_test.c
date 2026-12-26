#include "asking.h"
#include "auto_mode.h"

#define MODEL_SCENE_FOLDER "auto-mode-check"
#include "model_scene.h"

/** @file The rules of auto mode as Claude Code 2.1.358 told them, two of each kind, and who answers its check. */

#define NOT_NAMED "\"model\":null,\"name\":null,\"offer\":null}"
#define BY_LOGIN "{\"answeredBy\":\"login\"," NOT_NAMED
#define BY_NOBODY "{\"answeredBy\":\"nobody\"," NOT_NAMED
#define BY_BIG(offer) "{\"answeredBy\":\"model\",\"model\":\"big\",\"name\":\"Big One\",\"offer\":" offer "}"
#define OFFER                                                                                                         \
    "\"In auto mode Claude Code has Sonnet check what it is about to do, and Big One answers for Sonnet now. You can give "  \
    "Sonnet to your Claude login: parts of the conversation then go to Anthropic. If you do not, Claude Code may ask you "   \
    "each time instead.\""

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

static void expect_check(const char *stored, int has_own_login, const char *expected) {
    scene opened;
    open_scene(&opened, stored, PROVIDERS, has_own_login);
    cJSON *choices = choices_of(&opened);
    cJSON *check = auto_mode_check(choices, has_own_login);
    expect_json(check, expected, stored == NULL ? "nothing chosen" : stored);
    cJSON_Delete(check);
    close_scene(&opened, choices);
}

static void who_answers_the_check_is_who_answers_sonnet(void) {
    expect_check(NULL, 1, BY_LOGIN);
    expect_check(NULL, 0, BY_NOBODY);
    expect_check(MAP("\"opus\": [" LOGIN "], \"haiku\": [" BIG "]"), 1, BY_LOGIN);
    expect_check(MAP("\"opus\": [" BIG "]"), 1, BY_BIG(OFFER));
    expect_check(MAP("\"opus\": [" BIG "]"), 0, BY_BIG("null"));
    expect_check(MAP("\"opus\": [" SMALL "], \"sonnet\": [" BIG "]"), 1, BY_BIG("null"));
    expect_check(MAP("\"opus\": [" BIG "], \"sonnet\": [" LOGIN "]"), 1, BY_LOGIN);
}

int main(void) {
    cJSON *declared = declare_defaults();
    the_rules_have_a_title_each();
    who_answers_the_check_is_who_answers_sonnet();
    spisor_value_release(&defaults);
    cJSON_Delete(declared);
    return check_summary("auto_mode_test");
}
