#include <stdio.h>
#include <string.h>

#include "address_text.h"
#include "check.h"
#include "claude.h"
#include "environment/settings_files.h"
#include "environment/users_address.h"
#include "spisor/allocation.h"
#include "spisor/file.h"
#include "spisor/path.h"
#include "text.h"
#include "user_environment.h"

/**
 * @file
 * A token the user gave for one address is never sent to another, and no address of theirs has Claude Code go past the front
 * door unseen: `cc` starts nothing then, and names the address and the ways out.
 */

#define ROOT SCRATCH_PATH "/users-address"
#define USER ROOT "/user"
#define PROJECT ROOT "/project"
#define DOOR "http://127.0.0.1:40001"
#define UPSTREAM "https://models.example/v1"
#define SETTINGS_WITH(address) "{\"env\": {\"ANTHROPIC_BASE_URL\": \"" address "\"}}"

static void write_bytes(const char *path, const char *bytes, size_t length) {
    char folder[512];
    snprintf(folder, sizeof folder, "%s", path);
    *strrchr(folder, '/') = '\0';
    CHECK(spisor_make_directories(folder) == SPISOR_OK);
    CHECK(spisor_replace_file(path, (const uint8_t *)bytes, length) == SPISOR_OK);
}

static void write_text(const char *path, const char *text) {
    write_bytes(path, text, strlen(text));
}

static cJSON *users_variables(const char *name, const char *address) {
    cJSON *variables = cJSON_CreateObject();
    cJSON_AddStringToObject(variables, IS_WINDOWS ? "USERPROFILE" : "HOME", USER);
    if (address != NULL) {
        cJSON_AddStringToObject(variables, name, address);
    }
    return variables;
}

/** The refusal of a launch with variables, freed; NULL when it may start. */
static cJSON *refusal_with(const cJSON *variables, const char *upstream) {
    cJSON *refusal = NULL;
    claude_session session = {.environment = variables, .folder = PROJECT, .address = DOOR, .upstream = upstream};
    int may_start = is_address_left_to_us(&session, &refusal);
    CHECK(may_start == (refusal == NULL));
    return refusal;
}

static cJSON *refusal_of_variable(const char *name, const char *address, const char *upstream) {
    cJSON *variables = users_variables(name, address);
    cJSON *refusal = refusal_with(variables, upstream);
    cJSON_Delete(variables);
    return refusal;
}

static void expect_started(const char *address, const char *upstream) {
    cJSON *refusal = refusal_of_variable("ANTHROPIC_BASE_URL", address, upstream);
    check_text(refusal == NULL ? "started" : json_text(refusal, "message"), "started", address == NULL ? "no address" : address);
    cJSON_Delete(refusal);
}

static void expect_refused(const char *address, const char *shown) {
    char message[512];
    char fix[512];
    cJSON *refusal = refusal_of_variable("ANTHROPIC_BASE_URL", address, UPSTREAM);
    snprintf(message, sizeof message, "ANTHROPIC_BASE_URL is set to %s, and Claude Code would send what you sign in with there to "
             UPSTREAM " instead, so nothing was started", shown);
    snprintf(fix, sizeof fix, "set the setting upstream of claude-code-proxy to %s, or unset ANTHROPIC_BASE_URL", shown);
    check_text(refusal == NULL ? "started" : json_text(refusal, "message"), message, address);
    check_text(refusal == NULL ? "started" : json_text(refusal, "fix"), fix, address);
    cJSON_Delete(refusal);
}

static void an_address_of_the_users_is_refused_with_both_ways_out(void) {
    expect_refused("https://gateway.example", "https://gateway.example");
    expect_refused("https://models.example/v2", "https://models.example/v2");
    expect_refused("https://models.example:8443/v1", "https://models.example:8443/v1");
    expect_refused("http://models.example/v1", "http://models.example/v1");
    expect_refused("https://models.example/V1", "https://models.example/V1");
}

static void another_address_on_this_computer_is_none_of_ours(void) {
    expect_refused("http://127.0.0.1:40002", "http://127.0.0.1:40002");
    expect_refused("http://localhost:4000/v1", "http://localhost:4000/v1");
}

static void what_may_hold_a_key_is_never_shown(void) {
    expect_refused("https://me:hidden@gateway.example/v1?key=hidden#hidden", "https://gateway.example/v1");
    expect_refused("https://gateway.example/v1?mail=me@home.example", "https://gateway.example/v1");
    expect_refused("https://me:hid?den@gateway.example", "https://...");
    expect_refused("me:hidden@gateway.example", "gateway.example");
    expect_refused("https://me:hidden@models.example/v1", "https://models.example/v1");
    expect_refused("https://gateway.example/\n", "...");
}

static void an_address_the_front_door_passes_on_to_starts(void) {
    expect_started("https://models.example/v1", UPSTREAM);
    expect_started("https://MODELS.example:443/v1/", UPSTREAM);
    expect_started("https://models.example", "https://models.example/");
    expect_started(NULL, UPSTREAM);
    expect_started("", UPSTREAM);
}

static void the_front_doors_own_address_is_no_address_of_the_users(void) {
    expect_started(DOOR "/the-secret-of-a-session-before", UPSTREAM);
    expect_started(DOOR, NULL);
}

static void a_variable_named_in_another_case_counts_where_the_system_takes_it(void) {
    cJSON *refusal = refusal_of_variable("anthropic_base_url", "https://gateway.example", UPSTREAM);
    CHECK((refusal != NULL) == IS_WINDOWS);
    cJSON_Delete(refusal);
}

/** Expects a launch to be refused for the file at path holding bytes, which name `shown`, or to start for NULL. */
static void expect_of_file(const char *path, const char *bytes, size_t length, const char *shown) {
    cJSON *variables = users_variables(NULL, NULL);
    write_bytes(path, bytes, length);
    cJSON *refusal = refusal_with(variables, UPSTREAM);
    const char *message = json_text(refusal, "message");
    const char *fix = json_text(refusal, "fix");
    char named[256];
    snprintf(named, sizeof named, " sets ANTHROPIC_BASE_URL to %s, which Claude Code goes by and so past claude-code-proxy",
             shown == NULL ? "" : shown);
    if (shown == NULL) {
        check_text(message == NULL ? "started" : message, "started", bytes);
    } else {
        CHECK(message != NULL && strstr(message, named) != NULL && strstr(message, strrchr(path, '/') + 1) != NULL);
        CHECK(fix != NULL && strstr(fix, "take ANTHROPIC_BASE_URL out of the env in ") == fix);
        CHECK(message == NULL || strstr(message, "hidden") == NULL);
    }
    cJSON_Delete(refusal);
    cJSON_Delete(variables);
    CHECK(remove(path) == 0);
}

static void expect_of_text(const char *path, const char *text, const char *shown) {
    expect_of_file(path, text, strlen(text), shown);
}

/** Claude Code sets the `env` of its settings over what it is started with, a project's too. */
static void an_address_in_any_settings_file_is_refused(void) {
    static const char *const FILES[] = {USER "/.claude/settings.json", PROJECT "/.claude/settings.json",
                                        PROJECT "/.claude/settings.local.json"};
    for (size_t index = 0; index < sizeof FILES / sizeof *FILES; index++) {
        expect_of_text(FILES[index], SETTINGS_WITH("https://me:hidden@gateway.example/v1?key=hidden"), "https://gateway.example/v1");
        expect_of_text(FILES[index], SETTINGS_WITH(UPSTREAM), UPSTREAM);
        expect_of_text(FILES[index], SETTINGS_WITH(""), "nothing");
        expect_of_text(FILES[index], "{\"env\": {\"OTHER\": \"https://gateway.example\"}, \"ANTHROPIC_BASE_URL\": \"x\"}", NULL);
        expect_of_text(FILES[index], "{ broken", NULL);
        expect_of_text(FILES[index], "{\"env\": {}, \"env\": {\"ANTHROPIC_BASE_URL\": \"https://gateway.example\"}}",
                       "https://gateway.example");
    }
}

static void a_settings_file_is_read_as_claude_code_reads_it(void) {
    const char *text = "\xEF\xBB\xBF" SETTINGS_WITH("https://gateway.example");
    const char *sample = "{\"n\": \"\xC3\xA9\xE2\x82\xAC\", \"env\": {\"ANTHROPIC_BASE_URL\": \"https://gateway.example\"}}";
    static const unsigned units[] = {0xE9, 0x20AC};
    char wide[512] = "\xFF\xFE";
    size_t length = 2;
    size_t unit = 0;
    for (const char *at = sample; *at != '\0'; at++) {
        if ((unsigned char)*at < 0x80) {
            wide[length++] = *at;
            wide[length++] = '\0';
        } else if ((unsigned char)*at >= 0xC0) {
            wide[length++] = (char)(units[unit] & 0xFF);
            wide[length++] = (char)(units[unit++] >> 8);
        }
    }
    expect_of_text(USER "/.claude/settings.json", text, "https://gateway.example");
    expect_of_file(USER "/.claude/settings.json", wide, length, "https://gateway.example");
}

static void the_folder_the_user_names_replaces_their_home(void) {
    cJSON *variables = users_variables("CLAUDE_CONFIG_DIR", ROOT "/configured");
    write_text(USER "/.claude/settings.json", SETTINGS_WITH("https://gateway.example"));
    write_text(ROOT "/configured/settings.json", "{}");
    CHECK(refusal_with(variables, UPSTREAM) == NULL);
    write_text(ROOT "/configured/settings.json", SETTINGS_WITH("https://gateway.example"));
    cJSON *refusal = refusal_with(variables, UPSTREAM);
    CHECK(refusal != NULL);
    cJSON_Delete(refusal);
    cJSON_Delete(variables);
    CHECK(remove(ROOT "/configured/settings.json") == 0 && remove(USER "/.claude/settings.json") == 0);
}

/** Expects the last file read from folder to be the user's own of the checkout at root, NULL for no repository. */
static void expect_repositorys_file(const char *folder, const char *root) {
    const char *segments[2] = {root == NULL ? folder : root, ".claude/settings.local.json"};
    char *expected = spisor_path_join(IS_WINDOWS, segments, 2);
    cJSON *variables = users_variables(NULL, NULL);
    cJSON *files = claude_settings_files(variables, folder, 1);
    CHECK(cJSON_GetArraySize(files) == (root == NULL ? 3 : 4));
    check_text(cJSON_GetStringValue(cJSON_GetArrayItem(files, cJSON_GetArraySize(files) - 1)), expected, folder);
    cJSON_Delete(files);
    cJSON_Delete(variables);
    spisor_memory_release(expected);
}

static void the_users_own_file_of_a_repository_is_found_from_a_folder_in_it(void) {
    write_text(ROOT "/repository/.git/HEAD", "ref: refs/heads/main\n");
    write_text(ROOT "/repository/in/it/file", "");
    write_text(ROOT "/repository/.git/worktrees/tree/commondir", "../..\n");
    write_text(ROOT "/tree/.git", "gitdir: ../repository/.git/worktrees/tree\n");
    write_text(ROOT "/tree/in/file", "");
    write_text(ROOT "/repository/.git/modules/part/HEAD", "ref: refs/heads/main\n");
    write_text(ROOT "/repository/part/.git", "gitdir: ../.git/modules/part\n");
    write_text(USER "/.git/HEAD", "ref: refs/heads/main\n");
    expect_repositorys_file(ROOT "/repository/in/it", ROOT "/repository");
    expect_repositorys_file(ROOT "/tree/in", ROOT "/repository");
    expect_repositorys_file(ROOT "/repository/part", ROOT "/repository/part");
    expect_repositorys_file(USER, NULL);
}

int main(void) {
    an_address_of_the_users_is_refused_with_both_ways_out();
    another_address_on_this_computer_is_none_of_ours();
    what_may_hold_a_key_is_never_shown();
    an_address_the_front_door_passes_on_to_starts();
    the_front_doors_own_address_is_no_address_of_the_users();
    a_variable_named_in_another_case_counts_where_the_system_takes_it();
    an_address_in_any_settings_file_is_refused();
    a_settings_file_is_read_as_claude_code_reads_it();
    the_folder_the_user_names_replaces_their_home();
    the_users_own_file_of_a_repository_is_found_from_a_folder_in_it();
    return check_summary("users_address_test");
}
