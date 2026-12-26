#include "asking.h"
#include "login.h"

/** @file What a page is told of Claude Code's own login, from what Claude Code 2.1.358 said and what its docs say of it. */

#define NOBODY                                                                                                        \
    "{\"isThere\":false,\"method\":\"none\",\"provider\":\"firstParty\",\"endsAt\":null,"                             \
    "\"folder\":\"/home/node/.claude\",\"signIn\":[\"auth\",\"login\"]}"
#define INVENTED_TOKEN                                                                                                \
    "{\"isThere\":true,\"method\":\"oauth_token\",\"provider\":\"firstParty\",\"endsAt\":null,"                       \
    "\"folder\":\"/home/node/.claude\",\"signIn\":[\"auth\",\"login\"]}"
#define KEY_HELPER                                                                                                    \
    "{\"isThere\":true,\"method\":\"api_key_helper\",\"provider\":\"firstParty\",\"endsAt\":null,"                    \
    "\"folder\":\"/home/node/.claude\",\"signIn\":[\"auth\",\"login\"]}"
#define ENDS                                                                                                          \
    "{\"isThere\":true,\"method\":\"claude.ai\",\"provider\":null,\"endsAt\":\"2027-01-04T10:00:00.000Z\","           \
    "\"folder\":null,\"signIn\":[\"auth\",\"login\"]}"

static claude_answer ask_login(const asking_page *page) {
    return answer_to(page, &CLAUDE_LOGIN_QUESTION, NULL);
}

static void nobody_is_signed_in(void) {
    asking_page page;
    open_page(&page, "nobody");
    answer_as_recorded(&page, "auth-status.out", "auth-status.json");
    write_text(page.folder, "auth-status.code", "1");
    claude_answer answer = ask_login(&page);
    CHECK(answer.state == CLAUDE_ANSWERED);
    expect_json(answer.value, NOBODY, "nobody");
    claude_free_answer(&answer);
    close_page(&page);
}

static void a_login_is_there(void) {
    asking_page page;
    open_page(&page, "login");
    answer_as_recorded(&page, "auth-status.out", "auth-status-invented-token.json");
    claude_answer answer = ask_login(&page);
    expect_json(answer.value, INVENTED_TOKEN, "one that does not tell its end");
    claude_free_answer(&answer);
    answer_as_recorded(&page, "auth-status.out", "auth-status-key-helper.json");
    answer = ask_login(&page);
    expect_json(answer.value, KEY_HELPER, "a helper that gives a key, which the settings name");
    claude_free_answer(&answer);
    write_text(page.folder, "auth-status.out",
               "{\"loggedIn\": true, \"authMethod\": \"claude.ai\", \"loginExpiresAt\": \"2027-01-04T10:00:00.000Z\"}");
    answer = ask_login(&page);
    expect_json(answer.value, ENDS, "one that tells its end");
    claude_free_answer(&answer);
    close_page(&page);
}

static void what_is_no_answer_is_a_failure(void) {
    asking_page page;
    open_page(&page, "no-login");
    write_text(page.folder, "auth-status.err", "error: unknown command 'auth'\n");
    write_text(page.folder, "auth-status.code", "1");
    claude_answer answer = ask_login(&page);
    expect_failure(&answer, "claude auth status failed: error: unknown command 'auth'", "a version without it");
    claude_free_answer(&answer);
    write_text(page.folder, "auth-status.code", "3");
    write_text(page.folder, "auth-status.err", " \n");
    answer = ask_login(&page);
    expect_failure(&answer, "claude auth status ended with 3", "no word");
    claude_free_answer(&answer);
    write_text(page.folder, "auth-status.code", "0");
    answer = ask_login(&page);
    expect_failure(&answer, "claude auth status did not answer with JSON", "nothing at all");
    claude_free_answer(&answer);
    write_text(page.folder, "auth-status.out", "{\"isSignedIn\": true}");
    answer = ask_login(&page);
    expect_failure(&answer, "does not say whether you are signed in", "another form");
    claude_free_answer(&answer);
    close_page(&page);
}

int main(void) {
    nobody_is_signed_in();
    a_login_is_there();
    what_is_no_answer_is_a_failure();
    return check_summary("login_test");
}
