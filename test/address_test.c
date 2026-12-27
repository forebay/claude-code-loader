#include <stdio.h>
#include <string.h>

#include "check.h"
#include "environment/address.h"
#include "program/environment.h"
#include "spisor/file.h"
#include "system.h"

/**
 * @file
 * Claude Code is told the front door's address, and its token only when it has no login of its own, so a user signed in
 * on their own keeps sending their own credentials through the front door.
 */

#define ADDRESS "http://127.0.0.1:40001/secret"
#define TOKEN "sk-placeholder"

static const front_door DOOR = {ADDRESS, "Bearer " TOKEN};
static char scratch[1024];

static const char *home_variable(void) {
    return IS_WINDOWS ? "USERPROFILE" : "HOME";
}

static void make_folder(const char *name) {
    char path[1200];
    snprintf(path, sizeof path, "%s/%s", scratch, name);
    CHECK(spisor_make_directories(path) == SPISOR_OK);
}

static void write_file(const char *folder, const char *name, const char *content) {
    char path[1200];
    snprintf(path, sizeof path, "%s/%s/%s", scratch, folder, name);
    FILE *file = fopen(path, "wb");
    CHECK(file != NULL);
    if (file != NULL) {
        fputs(content, file);
        fclose(file);
    }
}

static void write_state(const char *folder, const char *content) {
    write_file(folder, ".claude.json", content);
}

#define ACCOUNT "{\"oauthAccount\": {\"id\": \"1\"}}"
#define LOGIN_WITH(scopes, tokens) "{\"claudeAiOauth\": {\"scopes\": " scopes ", " tokens "}}"
#define LOGIN(tokens) LOGIN_WITH("[\"user:profile\", \"user:inference\"]", tokens)
#define SIGNED_IN LOGIN("\"accessToken\": \"a\", \"refreshToken\": \"r\", \"expiresAt\": 1")

/** Expects the token Claude Code starts with, NULL for none, where the user has variables and their folder is home. */
static void expect_token_on(int is_on_mac, const char *variables, const char *home, const char *expected, const char *label) {
    char path[1200];
    cJSON *refusal = NULL;
    cJSON *environment = cJSON_Parse(variables);
    snprintf(path, sizeof path, "%s/%s", scratch, home);
    cJSON_AddStringToObject(environment, home_variable(), path);
    const settled_logins logins = {environment, 0, 0};
    cJSON *started = environment_through(environment, &logins, &DOOR, is_on_mac, &refusal);
    const char *token = spisor_program_variable(started, "ANTHROPIC_AUTH_TOKEN");
    CHECK(started != NULL && refusal == NULL);
    check_text(spisor_program_variable(started, "ANTHROPIC_BASE_URL"), ADDRESS, label);
    check_text(token == NULL ? "none" : token, expected == NULL ? "none" : expected, label);
    CHECK(is_handed_placeholder(started, &DOOR) == (expected != NULL && strcmp(expected, TOKEN) == 0));
    cJSON_Delete(refusal);
    cJSON_Delete(started);
    cJSON_Delete(environment);
}

static void expect_token(const char *variables, const char *home, const char *expected, const char *label) {
    expect_token_on(0, variables, home, expected, label);
}

static void a_login_variable_keeps_the_placeholder_out(void) {
    expect_token("{\"ANTHROPIC_API_KEY\": \"sk-own\"}", "empty", NULL, "an api key");
    expect_token("{\"CLAUDE_CODE_OAUTH_TOKEN\": \"own\"}", "empty", NULL, "an oauth token");
    expect_token("{\"ANTHROPIC_API_KEY\": \"  \"}", "empty", TOKEN, "a blank api key");
}

static void a_token_of_its_own_in_the_placeholder_variable_is_kept(void) {
    expect_token("{\"ANTHROPIC_AUTH_TOKEN\": \"mine\"}", "empty", "mine", "another auth token");
    expect_token("{\"ANTHROPIC_AUTH_TOKEN\": \" sk-placeholder \"}", "empty", TOKEN,
                 "the placeholder itself");
}

/** @implNote Measured with Claude Code 2.1.358: `auth status` and a session go by the file of the tokens, with an account or without. */
static void the_tokens_kept_are_the_login_and_the_account_is_none(void) {
    make_folder("signed-in/.claude");
    write_file("signed-in", ".claude/.credentials.json", SIGNED_IN);
    make_folder("whole/.claude");
    write_state("whole", ACCOUNT);
    write_file("whole", ".claude/.credentials.json", SIGNED_IN);
    make_folder("account");
    write_state("account", ACCOUNT);
    expect_token("{}", "signed-in", NULL, "tokens without an account");
    expect_token("{}", "whole", NULL, "tokens and an account");
    expect_token("{}", "account", TOKEN, "an account without tokens");
    expect_token("{}", "empty", TOKEN, "neither");
}

/** The keychain holds the tokens there, which is not asked, so the account alone tells of them. */
static void on_a_mac_an_account_or_the_tokens_are_a_login(void) {
    make_folder("null-account");
    write_state("null-account", "{\"oauthAccount\": null}");
    make_folder("no-account");
    write_state("no-account", "{\"theme\": \"dark\"}");
    expect_token_on(1, "{}", "account", NULL, "an account on a Mac");
    expect_token_on(1, "{}", "signed-in", NULL, "tokens in a file on a Mac");
    expect_token_on(1, "{}", "null-account", TOKEN, "a null account");
    expect_token_on(1, "{}", "no-account", TOKEN, "a state file without an account");
    expect_token_on(1, "{}", "empty", TOKEN, "no state file");
}

/** JSON cannot carry a lone backslash, so a Windows path is written with forward slashes, which Windows reads alike. */
static void forward_slashes(char *text) {
    for (; *text != '\0'; text++) {
        if (*text == '\\') {
            *text = '/';
        }
    }
}

static void the_configured_directory_replaces_the_home(void) {
    char variables[1400];
    snprintf(variables, sizeof variables, "{\"CLAUDE_CONFIG_DIR\": \"%s/signed-in/.claude\"}", scratch);
    forward_slashes(variables);
    expect_token(variables, "empty", NULL, "tokens in the configured directory");
    snprintf(variables, sizeof variables, "{\"CLAUDE_CONFIG_DIR\": \"%s/empty\"}", scratch);
    forward_slashes(variables);
    expect_token(variables, "signed-in", TOKEN, "a configured directory hiding the home's tokens");
}

/** @implNote Seen with Claude Code 2.1.358: a file of one blank is gone by as one that holds nothing, and only one of no byte is not. */
static void the_older_state_file_goes_before_the_other(void) {
    char variables[1400];
    make_folder("older/.claude");
    write_state("older", "{\"primaryApiKey\": \"sk-own\"}");
    expect_token("{}", "older", NULL, "no older state file");
    write_file("older/.claude", ".config.json", "");
    expect_token("{}", "older", NULL, "an older state file without a byte");
    write_file("older/.claude", ".config.json", " ");
    expect_token("{}", "older", TOKEN, "an older state file of one blank");
    write_file("older/.claude", ".config.json", "{}");
    expect_token("{}", "older", TOKEN, "an older state file without a login");
    write_state("older", "{}");
    write_file("older/.claude", ".config.json", "{\"primaryApiKey\": \"sk-own\"}");
    expect_token("{}", "older", NULL, "a login in the older state file");
    snprintf(variables, sizeof variables, "{\"CLAUDE_CONFIG_DIR\": \"%s/older/.claude\"}", scratch);
    forward_slashes(variables);
    expect_token(variables, "empty", NULL, "a login in the older state file of the configured directory");
    expect_token("{\"CLAUDE_CONFIG_DIR\": \"  \"}", "older", TOKEN, "a configured directory hiding the home's older state file");
    make_folder("folder/.claude/.config.json");
    write_state("folder", "{\"primaryApiKey\": \"sk-own\"}");
    expect_token("{}", "folder", NULL, "a folder in place of the older state file");
}

/** Claude Code takes blanks for the name of a folder, and only an empty value for none. */
static void a_configured_directory_of_blanks_is_no_home(void) {
    expect_token("{\"CLAUDE_CONFIG_DIR\": \"  \"}", "signed-in", TOKEN, "blanks hiding the home's tokens");
    expect_token("{\"CLAUDE_CONFIG_DIR\": \"\"}", "signed-in", NULL, "an empty value");
}

#define EMPTIED                                                                                                        \
    "{\"claudeAiOauth\": {\"accessToken\": \"\", \"refreshToken\": \"\", \"expiresAt\": 0}, \"other\": {\"accessToken\": \"x\"}}"

/** The application empties its tokens once a renewal is refused, and keeps the account. */
static void an_account_whose_tokens_were_emptied_is_no_login(void) {
    make_folder("emptied/.claude");
    write_state("emptied", ACCOUNT);
    write_file("emptied", ".claude/.credentials.json", EMPTIED);
    expect_token("{}", "emptied", TOKEN, "emptied tokens");
    expect_token("{\"ANTHROPIC_API_KEY\": \"sk-own\"}", "emptied", NULL, "an api key beside emptied tokens");
    write_state("emptied", "{\"oauthAccount\": {\"id\": \"1\"}, \"primaryApiKey\": \"sk-own\"}");
    expect_token("{}", "emptied", NULL, "a key the state file records beside emptied tokens");
}

/** Claude Code takes blanks for the name of a folder here too. */
static void the_folder_of_the_tokens_may_be_another(void) {
    expect_token("{\"CLAUDE_SECURESTORAGE_CONFIG_DIR\": \"\"}", "whole", NULL, "an empty folder for the tokens");
    expect_token("{\"CLAUDE_SECURESTORAGE_CONFIG_DIR\": \"  \"}", "whole", TOKEN, "blanks for the folder of the tokens");
}

static void only_tokens_that_can_be_used_are_a_login(void) {
    static const struct {
        const char *file;
        const char *expected;
    } CASES[] = {{LOGIN("\"accessToken\": \"a\""), NULL},
                 {LOGIN("\"accessToken\": \"a\", \"expiresAt\": null"), NULL},
                 {LOGIN("\"accessToken\": \"a\", \"refreshToken\": \"\", \"expiresAt\": 99999999999999"), NULL},
                 {LOGIN("\"accessToken\": \"a\", \"refreshToken\": \"\", \"expiresAt\": 1"), TOKEN},
                 {LOGIN("\"accessToken\": \"a\", \"refreshToken\": null, \"expiresAt\": 1"), TOKEN},
                 {LOGIN("\"accessToken\": \"\", \"refreshToken\": \"r\""), TOKEN},
                 {LOGIN("\"accessToken\": 1, \"refreshToken\": \"r\""), TOKEN},
                 {"{\"claudeAiOauth\": {}}", TOKEN},
                 {"{\"claudeAiOauth\": {\"accessToken\": \"a\", \"refreshToken\": \"r\"}}", TOKEN},
                 {LOGIN_WITH("null", "\"accessToken\": \"a\", \"refreshToken\": \"r\""), TOKEN},
                 {LOGIN_WITH("[]", "\"accessToken\": \"a\", \"refreshToken\": \"r\""), TOKEN},
                 {LOGIN_WITH("[\"user:profile\", 1]", "\"accessToken\": \"a\", \"refreshToken\": \"r\""), TOKEN},
                 {"{\"claudeAiOauth\": null}", TOKEN},
                 {"{}", TOKEN},
                 {"[]", TOKEN},
                 {"", TOKEN},
                 {"{\"claudeAiOauth\": {\"accessToken\": \"a\"", TOKEN}};
    make_folder("doubtful/.claude");
    write_state("doubtful", ACCOUNT);
    for (size_t index = 0; index < sizeof CASES / sizeof *CASES; index++) {
        write_file("doubtful", ".claude/.credentials.json", CASES[index].file);
        expect_token("{}", "doubtful", CASES[index].expected, CASES[index].file);
    }
}

/** Claude Code asks the keychain first there, so a file it left behind says nothing against the account. */
static void on_a_mac_emptied_tokens_leave_the_account_a_login(void) {
    write_state("emptied", ACCOUNT);
    expect_token_on(1, "{}", "emptied", NULL, "emptied tokens on a Mac");
}

static void a_configured_directory_replaces_the_token_file_of_the_home(void) {
    char variables[2800];
    make_folder("configured");
    write_state("configured", ACCOUNT);
    write_file("configured", ".credentials.json", SIGNED_IN);
    snprintf(variables, sizeof variables, "{\"CLAUDE_CONFIG_DIR\": \"%s/configured\"}", scratch);
    forward_slashes(variables);
    expect_token(variables, "empty", NULL, "tokens in the configured directory");
    snprintf(variables, sizeof variables, "{\"CLAUDE_CONFIG_DIR\": \"%s/configured\", \"CLAUDE_SECURESTORAGE_CONFIG_DIR\": \"%s/empty\"}", scratch,
             scratch);
    forward_slashes(variables);
    expect_token(variables, "empty", TOKEN, "tokens where Claude Code looks no more");
}

static void expect_refused(const char *authorization, const char *label) {
    front_door door = {ADDRESS, authorization};
    cJSON *refusal = NULL;
    cJSON *environment = cJSON_Parse("{\"ANTHROPIC_API_KEY\": \"sk-own\"}");
    const settled_logins logins = {environment, 0, 0};
    cJSON *started = environment_through(environment, &logins, &door, 0, &refusal);
    const char *message = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(refusal, "message"));
    const char *fix = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(refusal, "fix"));
    CHECK(started == NULL);
    CHECK(message != NULL && strstr(message, "proxy.placeholderAuthorization of claude-code-proxy") != NULL);
    CHECK(message != NULL && strstr(message, "\"Bearer \"") != NULL);
    CHECK(message != NULL && strstr(message, "sk-") == NULL);
    check_text(fix, "set proxy.placeholderAuthorization of claude-code-proxy to \"Bearer \" followed by any token, with no space at "
                    "either end and no control character", label);
    cJSON_Delete(refusal);
    cJSON_Delete(started);
    cJSON_Delete(environment);
}

static void a_setting_claude_code_cannot_send_is_refused_by_its_name(void) {
    expect_refused("sk-without-its-prefix", "no prefix");
    expect_refused("bearer sk-in-lower-case", "another prefix");
    expect_refused("Bearer ", "nothing after it");
    expect_refused("Bearer  sk-spaced", "a space at its start");
    expect_refused("Bearer sk-line\n", "a control character");
    expect_refused(NULL, "not set");
}

static void what_is_set_over_an_environment_replaces_the_same_name(void) {
    cJSON *base = cJSON_Parse("{\"Path\": \"mine\", \"KEPT\": \"1\"}");
    cJSON *over = cJSON_Parse("{\"PATH\": \"new\"}");
    cJSON *whole = environment_with(base, over);
    check_text(spisor_program_variable(whole, "PATH"), "new", "the new value");
    check_text(spisor_program_variable(whole, "KEPT"), "1", "another variable");
    CHECK(cJSON_GetArraySize(whole) == (IS_WINDOWS ? 2 : 3));
    cJSON_Delete(whole);
    cJSON_Delete(over);
    cJSON_Delete(base);
}

int main(void) {
    snprintf(scratch, sizeof scratch, "%s/address", SCRATCH_PATH);
    make_folder("empty");
    a_login_variable_keeps_the_placeholder_out();
    a_token_of_its_own_in_the_placeholder_variable_is_kept();
    the_tokens_kept_are_the_login_and_the_account_is_none();
    on_a_mac_an_account_or_the_tokens_are_a_login();
    the_configured_directory_replaces_the_home();
    a_configured_directory_of_blanks_is_no_home();
    the_older_state_file_goes_before_the_other();
    an_account_whose_tokens_were_emptied_is_no_login();
    the_folder_of_the_tokens_may_be_another();
    only_tokens_that_can_be_used_are_a_login();
    on_a_mac_emptied_tokens_leave_the_account_a_login();
    a_configured_directory_replaces_the_token_file_of_the_home();
    a_setting_claude_code_cannot_send_is_refused_by_its_name();
    what_is_set_over_an_environment_replaces_the_same_name();
    return check_summary("address_test");
}
