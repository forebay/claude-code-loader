#include "asking.h"
#include "login.h"

/** @file What a page is told of Claude Code's own login, from what Claude Code 2.1.358 said and what its docs say of it. */

#define NOBODY                                                                                                        \
    "{\"isThere\":false,\"method\":\"none\",\"provider\":\"firstParty\",\"endsAt\":null,"                             \
    "\"folder\":\"/home/node/.claude\",\"keySource\":null,\"signIn\":[\"auth\",\"login\"]}"
#define INVENTED_TOKEN                                                                                                \
    "{\"isThere\":true,\"method\":\"oauth_token\",\"provider\":\"firstParty\",\"endsAt\":null,"                       \
    "\"folder\":\"/home/node/.claude\",\"keySource\":null,\"signIn\":[\"auth\",\"login\"]}"
#define KEY_HELPER                                                                                                    \
    "{\"isThere\":true,\"method\":\"api_key_helper\",\"provider\":\"firstParty\",\"endsAt\":null,"                    \
    "\"folder\":\"/home/node/.claude\",\"keySource\":\"apiKeyHelper\",\"signIn\":[\"auth\",\"login\"]}"
#define ENDS                                                                                                          \
    "{\"isThere\":true,\"method\":\"claude.ai\",\"provider\":null,\"endsAt\":\"2027-01-04T10:00:00.000Z\","           \
    "\"folder\":null,\"keySource\":null,\"signIn\":[\"auth\",\"login\"]}"

static spisor_program_answer ask_login(const asking_page *page) {
    return answer_to(page, &CLAUDE_LOGIN_QUESTION, NULL);
}

static void nobody_is_signed_in(void) {
    asking_page page;
    open_page(&page, "nobody");
    answer_as_recorded(&page, "auth-status.out", "auth-status.json");
    write_text(page.folder, "auth-status.code", "1");
    spisor_program_answer answer = ask_login(&page);
    CHECK(answer.state == SPISOR_PROGRAM_ANSWERED);
    expect_json(answer.value, NOBODY, "nobody");
    spisor_program_free_answer(&answer);
    close_page(&page);
}

static void a_login_is_there(void) {
    asking_page page;
    open_page(&page, "login");
    answer_as_recorded(&page, "auth-status.out", "auth-status-invented-token.json");
    spisor_program_answer answer = ask_login(&page);
    expect_json(answer.value, INVENTED_TOKEN, "one that does not tell its end");
    spisor_program_free_answer(&answer);
    answer_as_recorded(&page, "auth-status.out", "auth-status-key-helper.json");
    answer = ask_login(&page);
    expect_json(answer.value, KEY_HELPER, "a helper that gives a key, which the settings name");
    spisor_program_free_answer(&answer);
    write_text(page.folder, "auth-status.out",
               "{\"loggedIn\": true, \"authMethod\": \"claude.ai\", \"loginExpiresAt\": \"2027-01-04T10:00:00.000Z\"}");
    answer = ask_login(&page);
    expect_json(answer.value, ENDS, "one that tells its end");
    spisor_program_free_answer(&answer);
    close_page(&page);
}

static void what_is_no_answer_is_a_failure(void) {
    asking_page page;
    open_page(&page, "no-login");
    write_text(page.folder, "auth-status.err", "error: unknown command 'auth'\n");
    write_text(page.folder, "auth-status.code", "1");
    spisor_program_answer answer = ask_login(&page);
    expect_failure(&answer, "claude auth status failed: error: unknown command 'auth'", "a version without it");
    spisor_program_free_answer(&answer);
    write_text(page.folder, "auth-status.code", "3");
    write_text(page.folder, "auth-status.err", " \n");
    answer = ask_login(&page);
    expect_failure(&answer, "claude auth status ended with 3", "no word");
    spisor_program_free_answer(&answer);
    write_text(page.folder, "auth-status.code", "0");
    answer = ask_login(&page);
    expect_failure(&answer, "claude auth status did not answer with JSON", "nothing at all");
    spisor_program_free_answer(&answer);
    write_text(page.folder, "auth-status.out", "{\"isSignedIn\": true}");
    answer = ask_login(&page);
    expect_failure(&answer, "does not say whether you are signed in", "another form");
    spisor_program_free_answer(&answer);
    close_page(&page);
}

static int is_asked_of(const asking_page *page, const char *application) {
    cJSON *told = cJSON_Parse(application);
    spisor_program_asker *asker = spisor_program_open_asker(&page->place, &CLAUDE_LOGIN_QUESTION);
    int is_asked = ask_login_of(asker, told);
    spisor_program_wait_for_asker(asker, PATIENCE_MILLISECONDS);
    spisor_program_close_asker(asker);
    cJSON_Delete(told);
    return is_asked;
}

static void only_a_version_that_is_new_enough_is_asked(void) {
    asking_page page;
    open_page(&page, "login-of");
    CHECK(!is_asked_of(&page, "{\"state\":\"unknown\"}"));
    CHECK(!is_asked_of(&page, "{\"state\":\"too-old\"}"));
    CHECK(!is_asked_of(&page, "{\"state\":\"missing\"}"));
    CHECK(!has_file(page.folder, "calls"));
    CHECK(is_asked_of(&page, "{\"state\":\"usable\"}"));
    CHECK(has_file(page.folder, "calls"));
    close_page(&page);
}

int main(void) {
    only_a_version_that_is_new_enough_is_asked();
    nobody_is_signed_in();
    a_login_is_there();
    what_is_no_answer_is_a_failure();
    return check_summary("login_test");
}
