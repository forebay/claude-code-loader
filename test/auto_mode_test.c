#include "asking.h"
#include "auto_mode.h"

#define MODEL_SCENE_FOLDER "auto-mode-check"
#include "model_scene.h"
#include "settled_login.h"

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
    spisor_program_answer answer = answer_to(&page, &CLAUDE_AUTO_MODE_QUESTION, NULL);
    CHECK(answer.state == SPISOR_PROGRAM_ANSWERED);
    CHECK(cJSON_GetArraySize(member(answer.value, "softDeny")) == 2);
    expect_title(answer.value, "allow", 0, "Security Discussion", "Reading, discussing");
    expect_title(answer.value, "softDeny", 0, "Git Destructive", "A force-push");
    expect_title(answer.value, "hardDeny", 0, "Data Exfiltration", "Sensitive data");
    expect_title(answer.value, "environment", 0, "Organization", "None configured");
    spisor_program_free_answer(&answer);
    write_text(page.folder, "auto-mode-config.out",
               "{\"allow\":[\"[any: kind] x\"],\"soft_deny\":[7],\"hard_deny\":[],\"environment\":[\"Our farm\"]}");
    answer = answer_to(&page, &CLAUDE_AUTO_MODE_QUESTION, NULL);
    expect_json(answer.value,
                "{\"allow\":[{\"title\":\"[any: kind] x\",\"text\":null}],\"softDeny\":[],\"hardDeny\":[],"
                "\"environment\":[{\"title\":\"Our farm\",\"text\":null}]}",
                "rules of one part");
    spisor_program_free_answer(&answer);
    write_text(page.folder, "auto-mode-config.out", "{\"rules\":[]}");
    answer = answer_to(&page, &CLAUDE_AUTO_MODE_QUESTION, NULL);
    expect_failure(&answer, "did not answer with the rules", "another form");
    spisor_program_free_answer(&answer);
    close_page(&page);
}

/** Expects rule to be told as the JSON told. */
static void expect_rule(const asking_page *page, const char *rule, const char *told) {
    char text[512];
    snprintf(text, sizeof text, "{\"allow\":[\"%s\"],\"soft_deny\":[],\"hard_deny\":[],\"environment\":[]}", rule);
    write_text(page->folder, "auto-mode-config.out", text);
    spisor_program_answer answer = answer_to(page, &CLAUDE_AUTO_MODE_QUESTION, NULL);
    expect_json(cJSON_GetArrayItem(member(answer.value, "allow"), 0), told, rule);
    spisor_program_free_answer(&answer);
}

static void a_title_loses_nothing_the_user_wrote(void) {
    asking_page page;
    open_page(&page, "titles");
    expect_rule(&page, "Push [named+specifics]: x", "{\"title\":\"Push\",\"text\":\"x\"}");
    expect_rule(&page, "Push [named+specifics - **must name:** a: b]: x", "{\"title\":\"Push\",\"text\":\"x\"}");
    expect_rule(&page, "Push [main]: x", "{\"title\":\"Push [main]\",\"text\":\"x\"}");
    expect_rule(&page, "Run make *.o: x", "{\"title\":\"Run make *.o\",\"text\":\"x\"}");
    expect_rule(&page, "**Our** farm and 2**3: x", "{\"title\":\"Our farm and 2**3\",\"text\":\"x\"}");
    expect_rule(&page, "Never touch **main** [ever] ", "{\"title\":\"Never touch **main** [ever] \",\"text\":null}");
    close_page(&page);
}

static void expect_check(const char *stored, int has_own_login, const char *expected) {
    scene opened;
    open_scene(&opened, stored, PROVIDERS, has_own_login);
    cJSON *choices = choices_of(&opened);
    cJSON *check = auto_mode_check(choices, has_own_login ? &MODEL_CLAUDE_LOGIN : NULL);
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

static void expect_settled(const char *variables, const char *told_layers, int expected, const char *what) {
    cJSON *environment = cJSON_Parse(variables);
    cJSON *layers = cJSON_Parse(told_layers);
    int is_out_of_memory = 0;
    const claude_session session = {.environment = environment};
    int is_there = is_own_login_settled(&session, layers, "placeholder", &is_out_of_memory);
    check_text(is_there ? "a login" : "none", expected ? "a login" : "none", what);
    CHECK(!is_out_of_memory);
    cJSON_Delete(layers);
    cJSON_Delete(environment);
}

static void a_login_the_settings_name_counts(void) {
    expect_settled("{}", "[{\"hasKeyHelper\":null,\"env\":{}}]", 0, "no login");
    expect_settled("{}", "[{\"hasKeyHelper\":true,\"env\":{}}]", 1, "a helper that gives a key");
    expect_settled("{}", "[{\"hasKeyHelper\":true},{\"hasKeyHelper\":false}]", 0, "a helper taken back");
    expect_settled("{}", "[{\"env\":{\"ANTHROPIC_API_KEY\":\"invented\"}}]", 1, "a key in the settings");
    expect_settled("{\"ANTHROPIC_API_KEY\":\"invented\"}", "[{\"env\":{\"ANTHROPIC_API_KEY\":\"\"}}]", 0, "a key they empty");
    expect_settled("{\"CLAUDE_CODE_OAUTH_TOKEN\":\"invented\"}", "[]", 1, "a login token");
    expect_settled("{\"CLAUDE_CODE_OAUTH_TOKEN\":\"invented\",\"CLAUDE_CODE_SIMPLE\":\"1\"}", "[]", 0,
                   "a login token in bare mode");
}

int main(void) {
    cJSON *declared = declare_defaults();
    the_rules_have_a_title_each();
    a_title_loses_nothing_the_user_wrote();
    who_answers_the_check_is_who_answers_sonnet();
    a_login_the_settings_name_counts();
    spisor_value_release(&defaults);
    cJSON_Delete(declared);
    return check_summary("auto_mode_test");
}
