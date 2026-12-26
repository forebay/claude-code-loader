#include <stdio.h>
#include <string.h>

#include "check.h"
#include "claude.h"
#include "environment/settings_files.h"
#include "environment/settings_layers.h"
#include "environment/users_address.h"
#include "spisor/allocation.h"
#include "spisor/file.h"
#include "spisor/path.h"
#include "system.h"
#include "text.h"

#if defined(_WIN32)
#include <direct.h>
#define REMOVE_FOLDER _rmdir
#else
#include <unistd.h>
#define REMOVE_FOLDER rmdir
#endif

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
#define UNSURE "Claude Code may still find an address in it and go past claude-code-proxy, so nothing was started"
#define REPAIR "it is not valid JSON; Claude Code's own start message or a JSON checker shows the place"
#define SHOWN_UPSTREAM "https://models.example:443 and a path"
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
    cJSON *layers = claude_settings_layers(&session, &refusal);
    int may_start = layers != NULL && is_address_left_to_us(&session, layers, &refusal);
    cJSON_Delete(layers);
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

static void expect_said(const char *address, const char *upstream, const char *message, const char *fix) {
    cJSON *refusal = refusal_of_variable("ANTHROPIC_BASE_URL", address, upstream);
    check_text(refusal == NULL ? "started" : json_text(refusal, "message"), message, address);
    check_text(refusal == NULL ? "started" : json_text(refusal, "fix"), fix, address);
    cJSON_Delete(refusal);
}

/** Expects address, told as `shown`, to be refused, since what is meant for it would go to `instead`. */
static void expect_refused(const char *address, const char *shown, const char *instead) {
    char message[512];
    snprintf(message, sizeof message, "ANTHROPIC_BASE_URL is set to %s, and Claude Code would send what you sign in with "
             "there to %s instead, so nothing was started", shown, instead);
    expect_said(address, UPSTREAM, message,
                "set the setting upstream of claude-code-proxy to the same address, or unset ANTHROPIC_BASE_URL");
}

static void an_address_of_the_users_is_refused_with_both_ways_out(void) {
    expect_refused("https://gateway.example", "https://gateway.example:443", SHOWN_UPSTREAM);
    expect_refused("https://models.example:8443/v1", "https://models.example:8443 and a path", SHOWN_UPSTREAM);
    expect_refused("http://models.example/v1", "http://models.example:80 and a path", SHOWN_UPSTREAM);
    expect_refused("https://models.example/v2", "https://models.example:443 and a path", "another path there");
    expect_refused("https://models.example/V1", "https://models.example:443 and a path", "another path there");
}

static void another_address_on_this_computer_is_none_of_ours(void) {
    expect_refused("http://127.0.0.1:40002", "http://127.0.0.1:40002", SHOWN_UPSTREAM);
    expect_refused("http://localhost:4000/v1", "http://localhost:4000 and a path", SHOWN_UPSTREAM);
}

/** A key can stand in the path of an address, and anywhere in a text that is none. */
static void what_may_hold_a_key_is_never_shown(void) {
    expect_refused("https://gateway.example/hidden?key=hidden#hidden", "https://gateway.example:443 and a path", SHOWN_UPSTREAM);
    expect_refused("https://gateway.example/?mail=me@hidden.example", "https://gateway.example:443", SHOWN_UPSTREAM);
}

static void an_address_with_a_name_and_password_is_said_not_to_be_taken(void) {
    const char *fix = "take the name and password out of ANTHROPIC_BASE_URL, or unset it";
    expect_said("https://me:hidden@models.example/v1", UPSTREAM,
                "ANTHROPIC_BASE_URL is set to https://models.example:443 and a path, with a name and password in it, which is not "
                "taken, so nothing was started", fix);
    expect_said("HTTPS://me:hid@den@models.example", "https://me:hid@den@models.example",
                "ANTHROPIC_BASE_URL is set to https://models.example:443, with a name and password in it, which is not taken, "
                "so nothing was started", fix);
}

static void a_text_that_is_no_address_is_said_not_to_be_readable(void) {
    static const char *const TEXTS[] = {"https://models.example/v1 ", " https://models.example/v1", "https://models.example/v1\n",
                                        "me:hidden@gateway.example", "hidden", "ftp://hidden.example",
                                        "https://me:hid?den@gateway.example", "https://me:hidden@", "https://me:hidden@a.example "};
    for (size_t index = 0; index < sizeof TEXTS / sizeof *TEXTS; index++) {
        expect_said(TEXTS[index], UPSTREAM,
                    "ANTHROPIC_BASE_URL is set to an address that cannot be read, so nothing was started",
                    "set ANTHROPIC_BASE_URL to an address that begins with http:// or https:// and has no space, or unset it");
    }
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

/** The front door of a version before this one was handed on as `localhost`, and such an address can still stand there. */
static void any_name_of_this_computer_with_our_port_is_our_front_door(void) {
    expect_started("http://localhost:40001", UPSTREAM);
    expect_started("http://LOCALHOST:40001/v1/", UPSTREAM);
    expect_started("http://[::1]:40001", UPSTREAM);
    expect_started("http://127.0.0.2:40001", UPSTREAM);
    expect_refused("http://localhost.example:40001", "http://localhost.example:40001", SHOWN_UPSTREAM);
}

static void a_variable_named_in_another_case_counts_where_the_system_takes_it(void) {
    cJSON *refusal = refusal_of_variable("anthropic_base_url", "https://gateway.example", UPSTREAM);
    CHECK((refusal != NULL) == IS_WINDOWS);
    cJSON_Delete(refusal);
}

/** Expects a launch with the file at path holding bytes to say `said` and `advised` after its path, or to start for NULL. */
static void expect_of_file(const char *path, const char *bytes, size_t length, const char *said, const char *advised) {
    cJSON *variables = users_variables(NULL, NULL);
    const char *segments[2] = {path, "."};
    char *native = spisor_path_join(IS_WINDOWS, segments, 2);
    char message[1024] = "started";
    char fix[1024] = "started";
    if (said != NULL) {
        snprintf(message, sizeof message, "%s%s", native, said);
        snprintf(fix, sizeof fix, advised, native);
    }
    write_bytes(path, bytes, length);
    cJSON *refusal = refusal_with(variables, UPSTREAM);
    check_text(refusal == NULL ? "started" : json_text(refusal, "message"), message, bytes);
    check_text(refusal == NULL ? "started" : json_text(refusal, "fix"), fix, bytes);
    cJSON_Delete(refusal);
    cJSON_Delete(variables);
    spisor_memory_release(native);
    CHECK(remove(path) == 0);
}

#define TAKE_OUT "take ANTHROPIC_BASE_URL out of the env in %s"
#define TAKE_OUT_OR_PASS_ON                                                                                           \
    TAKE_OUT ", and to go on using that address set the setting upstream of claude-code-proxy to it"

/** Expects the file at path holding text to be refused for the address told as `shown`. */
static void expect_named(const char *path, const char *text, const char *shown, const char *advised) {
    char said[512];
    snprintf(said, sizeof said, " sets ANTHROPIC_BASE_URL to %s, which Claude Code goes by and so past claude-code-proxy, so "
             "nothing was started", shown);
    expect_of_file(path, text, strlen(text), said, advised);
}

static void expect_left(const char *path, const char *text) {
    expect_of_file(path, text, strlen(text), NULL, NULL);
}

static void expect_unreadable(const char *path, const char *text) {
    expect_of_file(path, text, strlen(text), " cannot be read, and " UNSURE, REPAIR);
}

/** Claude Code sets the `env` of its settings over what it is started with, a project's too. */
static void an_address_in_any_settings_file_is_refused(void) {
    static const char *const FILES[] = {USER "/.claude/settings.json", PROJECT "/.claude/settings.json",
                                        PROJECT "/.claude/settings.local.json"};
    for (size_t index = 0; index < sizeof FILES / sizeof *FILES; index++) {
        expect_named(FILES[index], SETTINGS_WITH("https://gateway.example/hidden?key=hidden"),
                     "https://gateway.example:443 and a path", TAKE_OUT_OR_PASS_ON);
        expect_named(FILES[index], SETTINGS_WITH(UPSTREAM), SHOWN_UPSTREAM, TAKE_OUT);
        expect_named(FILES[index], SETTINGS_WITH(""), "nothing", TAKE_OUT);
        expect_named(FILES[index], SETTINGS_WITH("https://me:hidden@gateway.example"),
                     "https://gateway.example:443, with a name and password in it", TAKE_OUT);
        expect_named(FILES[index], SETTINGS_WITH("hidden "), "an address that cannot be read", TAKE_OUT);
        expect_named(FILES[index], "{\"env\": {}, \"env\": {\"ANTHROPIC_BASE_URL\": \"https://gateway.example\"}}",
                     "https://gateway.example:443", TAKE_OUT_OR_PASS_ON);
        expect_left(FILES[index], "{\"env\": {\"OTHER\": \"https://gateway.example\"}, \"ANTHROPIC_BASE_URL\": \"x\"}");
    }
}

/** The front door would pass every request on to itself, were it told to. */
static void our_front_door_in_a_settings_file_is_refused_without_naming_it_as_upstream(void) {
    expect_named(USER "/.claude/settings.json", SETTINGS_WITH(DOOR), DOOR, TAKE_OUT);
    expect_named(USER "/.claude/settings.json", SETTINGS_WITH("http://localhost:40001"), "http://localhost:40001", TAKE_OUT);
}

/** Claude Code reads more than this program does, and what it finds in such a file nobody has looked at. */
static void a_settings_file_that_cannot_be_read_is_refused(void) {
    const char *file = PROJECT "/.claude/settings.json";
    char deep[4096] = "{\"n\": ";
    size_t length = strlen(deep);
    memset(deep + length, '[', 1500);
    memset(deep + length + 1500, ']', 1500);
    snprintf(deep + length + 3000, sizeof deep - length - 3000, ", \"env\": {\"ANTHROPIC_BASE_URL\": \"https://gateway.example\"}}");
    expect_unreadable(file, deep);
    expect_unreadable(file, "{\"x\": \"a\\u0000b\", \"env\": {\"ANTHROPIC_BASE_URL\": \"https://gateway.example\"}}");
    expect_unreadable(file, "{ broken");
    expect_unreadable(file, "{\"env\": {},}");
    expect_unreadable(file, "// a comment\n{\"env\": {}}");
    CHECK(spisor_make_directories(PROJECT "/.claude/settings.local.json") == SPISOR_OK);
    cJSON *variables = users_variables(NULL, NULL);
    cJSON *refusal = refusal_with(variables, UPSTREAM);
    CHECK(refusal != NULL && strstr(json_text(refusal, "message"), "settings.local.json cannot be read") != NULL);
    cJSON_Delete(refusal);
    cJSON_Delete(variables);
    CHECK(REMOVE_FOLDER(PROJECT "/.claude/settings.local.json") == 0);
}

static void a_settings_file_with_nothing_in_it_is_none(void) {
    expect_left(USER "/.claude/settings.json", "");
    expect_left(USER "/.claude/settings.json", " \r\n\t");
    expect_left(USER "/.claude/settings.json", "\xEF\xBB\xBF");
    expect_of_file(USER "/.claude/settings.json", "\xFF\xFE\n\0", 4, NULL, NULL);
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
    expect_named(USER "/.claude/settings.json", text, "https://gateway.example:443", TAKE_OUT_OR_PASS_ON);
    expect_of_file(USER "/.claude/settings.json", wide, length,
                   " sets ANTHROPIC_BASE_URL to https://gateway.example:443, which Claude Code goes by and so past claude-code-proxy, "
                   "so nothing was started", TAKE_OUT_OR_PASS_ON);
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
    cJSON *files = claude_settings_files(variables, folder, EVERY_SETTINGS, 1);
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
    write_text(ROOT "/repository/.git/worktrees/tree/gitdir", ROOT "/tree/.git\n");
    write_text(ROOT "/tree/.git", "gitdir: ../repository/.git/worktrees/tree\n");
    write_text(ROOT "/tree/in/file", "");
    write_text(ROOT "/repository/.git/modules/part/HEAD", "ref: refs/heads/main\n");
    write_text(ROOT "/repository/part/.git", "gitdir: ../.git/modules/part\n");
    write_text(USER "/.git/HEAD", "ref: refs/heads/main\n");
    write_text(ROOT "/bare.git/worktrees/tree/commondir", "../..\n");
    write_text(ROOT "/bare.git/worktrees/tree/gitdir", ROOT "/bare-tree/.git\n");
    write_text(ROOT "/bare-tree/.git", "gitdir: ../bare.git/worktrees/tree\n");
    write_text(ROOT "/bare-tree/in/file", "");
    write_text(ROOT "/hidden-bare/.git/worktrees/tree/commondir", "../..\n");
    write_text(ROOT "/hidden-bare/.git/worktrees/tree/gitdir", ROOT "/hidden-tree/.git\n");
    write_text(ROOT "/hidden-tree/.git", "gitdir: ../hidden-bare/.git/worktrees/tree\n");
    expect_repositorys_file(ROOT "/repository/in/it", ROOT "/repository");
    expect_repositorys_file(ROOT "/tree/in", ROOT "/repository");
    expect_repositorys_file(ROOT "/repository/part", ROOT "/repository/part");
    expect_repositorys_file(USER, NULL);
    expect_repositorys_file(ROOT "/bare-tree", NULL);
    expect_repositorys_file(ROOT "/bare-tree/in", NULL);
    expect_repositorys_file(ROOT "/hidden-tree", ROOT "/hidden-bare");
}

int main(void) {
    an_address_of_the_users_is_refused_with_both_ways_out();
    another_address_on_this_computer_is_none_of_ours();
    what_may_hold_a_key_is_never_shown();
    an_address_with_a_name_and_password_is_said_not_to_be_taken();
    a_text_that_is_no_address_is_said_not_to_be_readable();
    an_address_the_front_door_passes_on_to_starts();
    the_front_doors_own_address_is_no_address_of_the_users();
    any_name_of_this_computer_with_our_port_is_our_front_door();
    a_variable_named_in_another_case_counts_where_the_system_takes_it();
    an_address_in_any_settings_file_is_refused();
    our_front_door_in_a_settings_file_is_refused_without_naming_it_as_upstream();
    a_settings_file_that_cannot_be_read_is_refused();
    a_settings_file_with_nothing_in_it_is_none();
    a_settings_file_is_read_as_claude_code_reads_it();
    the_folder_the_user_names_replaces_their_home();
    the_users_own_file_of_a_repository_is_found_from_a_folder_in_it();
    return check_summary("users_address_test");
}
