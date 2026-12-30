#include <stdio.h>

#include "check.h"
#include "find_claude.h"
#include "spisor/allocation.h"
#include "spisor/file.h"
#include "spisor/path.h"
#include "system.h"

#if defined(_WIN32)
#define USER_VARIABLE "USERPROFILE"
#define ELSEWHERE "C:\\elsewhere"
#define NATIVE "C:\\native"
#else
#define USER_VARIABLE "HOME"
#define ELSEWHERE "/elsewhere"
#define NATIVE "/native"
#endif

static char *below(const char *folder, const char *rest) {
    const char *segments[2] = {folder, rest};
    return spisor_path_join(IS_WINDOWS, segments, 2);
}

/** A new user's folder for the test called label, freed. */
static char *new_user(const char *label) {
    char name[128];
    char *user = NULL;
    for (int run = 0; user == NULL || spisor_probe_file(user) == SPISOR_FILE_PRESENT; run++) {
        spisor_memory_release(user);
        snprintf(name, sizeof name, "home-%s-%d", label, run);
        user = below(SCRATCH_PATH, name);
    }
    CHECK(spisor_make_directories(user) == SPISOR_OK);
    return user;
}

static void make_folder(const char *user, const char *rest) {
    char *folder = below(user, rest);
    CHECK(spisor_make_directories(folder) == SPISOR_OK);
    spisor_memory_release(folder);
}

static void expect_home(const cJSON *environment, const char *folder, const char *rest, const char *label) {
    cJSON *refusal = NULL;
    char *home = spisor_program_home(environment, CLAUDE_HOME_PLACES, CLAUDE_HOME_PLACE_COUNT, &refusal);
    char *expected = below(folder, rest);
    check_text(home, expected, label);
    CHECK(refusal == NULL);
    spisor_memory_release(expected);
    spisor_memory_release(home);
    cJSON_Delete(refusal);
}

static void expect_refused(const cJSON *environment, const char *message, const char *label) {
    cJSON *refusal = NULL;
    char *home = spisor_program_home(environment, CLAUDE_HOME_PLACES, CLAUDE_HOME_PLACE_COUNT, &refusal);
    CHECK(home == NULL);
    check_text(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(refusal, "message")), message, label);
    CHECK(cJSON_GetObjectItemCaseSensitive(refusal, "fix") != NULL);
    spisor_memory_release(home);
    cJSON_Delete(refusal);
}

static void set(cJSON *environment, const char *name, const char *value) {
    cJSON_DeleteItemFromObjectCaseSensitive(environment, name);
    cJSON_AddStringToObject(environment, name, value);
}

static void the_users_variables_go_first(void) {
    char *user = new_user("variables");
    cJSON *environment = cJSON_CreateObject();
    make_folder(user, ".claude");
    set(environment, USER_VARIABLE, user);
    set(environment, "CLAUDE_CONFIG_DIR", NATIVE);
    expect_home(environment, NATIVE, ".", "Claude Code's own variable");
    set(environment, "HUB_CLAUDE_DIR", ELSEWHERE);
    expect_home(environment, ELSEWHERE, ".", "the variable of this loader before it");
    set(environment, "HUB_CLAUDE_DIR", "");
    expect_home(environment, NATIVE, ".", "an empty one is none");
    cJSON_Delete(environment);
    spisor_memory_release(user);
}

static void a_relative_folder_is_refused_by_the_name_of_its_variable(void) {
    cJSON *environment = cJSON_CreateObject();
    set(environment, USER_VARIABLE, ELSEWHERE);
    set(environment, "CLAUDE_CONFIG_DIR", "claude");
    expect_refused(environment, "CLAUDE_CONFIG_DIR is \"claude\", which is a relative path", "Claude Code's own");
    set(environment, "HUB_CLAUDE_DIR", "./hub");
    expect_refused(environment, "HUB_CLAUDE_DIR is \"./hub\", which is a relative path", "this loader's");
    cJSON_Delete(environment);
}

static void without_a_variable_it_is_the_folder_that_is_there(void) {
    char *user = new_user("folders");
    cJSON *environment = cJSON_CreateObject();
    set(environment, USER_VARIABLE, user);
    expect_home(environment, user, ".claude", "neither is there");
    make_folder(user, ".config");
    char *file = below(user, ".config/claude");
    CHECK(spisor_replace_file(file, (const uint8_t *)"", 0) == SPISOR_OK);
    expect_home(environment, user, ".claude", "a file is no folder");
    CHECK(remove(file) == 0);
    spisor_memory_release(file);
    make_folder(user, ".config/claude");
    expect_home(environment, user, ".config/claude", "the second alone");
    make_folder(user, ".claude");
    expect_home(environment, user, ".claude", "both");
    cJSON_Delete(environment);
    spisor_memory_release(user);
}

static void without_a_user_it_is_refused(void) {
    cJSON *environment = cJSON_CreateObject();
    expect_refused(environment, "the folder of your user is not known, since " USER_VARIABLE " names none", "nobody");
    set(environment, "HOME", IS_WINDOWS ? ELSEWHERE : "");
    set(environment, USER_VARIABLE, "");
    expect_refused(environment, "the folder of your user is not known, since " USER_VARIABLE " names none", "an empty one");
    set(environment, USER_VARIABLE, "somewhere");
    expect_refused(environment, USER_VARIABLE " is \"somewhere\", which is a relative path", "a relative one");
    cJSON_Delete(environment);
}

static void a_variable_is_found_as_the_system_finds_it(void) {
    cJSON *environment = cJSON_CreateObject();
    set(environment, "Claude_Config_Dir", NATIVE);
    set(environment, USER_VARIABLE, ELSEWHERE);
    expect_home(environment, IS_WINDOWS ? NATIVE : ELSEWHERE, IS_WINDOWS ? "." : ".claude", "in another case");
    cJSON_Delete(environment);
}

int main(void) {
    the_users_variables_go_first();
    a_relative_folder_is_refused_by_the_name_of_its_variable();
    without_a_variable_it_is_the_folder_that_is_there();
    without_a_user_it_is_refused();
    a_variable_is_found_as_the_system_finds_it();
    return check_summary("find_claude_test");
}
