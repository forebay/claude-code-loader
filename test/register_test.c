#include "native_host_fixture.h"

#include "claude_world.h"

/**
 * @file
 * The loader as the catalog has it, installed by the real spisor-host into a scratch machine with a stand-in for Claude
 * Code: its commands and its entry, over the ones version 1.15.0 left, which was a description spisor-host ran.
 */

#define HOOKS "entries/" CLAUDE_LOADER "/hooks/hooks.json"
#define USERS_SETTINGS                                                                                                \
    "{\n\t\"model\": \"sonnet\",\n\t\"enabledPlugins\": { \"own@market\": true },\n"                                  \
    "\t\"hooks\": { \"Stop\": [{ \"hooks\": [{ \"type\": \"command\", \"command\": \"mine\" }] }] }\n}\n"

/** Expects the commands of the loader in the folder of spisor's own, with cc when has_cc. */
static void expect_commands(const host_world *world, int has_cc) {
    CHECK(exists_in(world->base.state, "bin/cc" EXECUTABLE_ENDING) == has_cc);
    CHECK(exists_in(world->base.state, "bin/ccl" EXECUTABLE_ENDING));
    CHECK(exists_in(world->base.state, "bin/" CLAUDE_LOADER EXECUTABLE_ENDING));
}

static cJSON *settings_in(const host_world *world) {
    return json_in(world->base.user, ".claude/settings.json");
}

/** Expects the user's own settings beside the two members of the entry, which are there when is_there. */
static void expect_settings(const host_world *world, int is_there, const char *label) {
    cJSON *settings = settings_in(world);
    cJSON *plugins = cJSON_GetObjectItemCaseSensitive(settings, "enabledPlugins");
    check_text(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(settings, "model")), "sonnet", label);
    CHECK(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(plugins, "own@market")));
    CHECK(cJSON_HasObjectItem(cJSON_GetObjectItemCaseSensitive(settings, "hooks"), "Stop"));
    CHECK(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(plugins, "spisor@spisor")) == is_there);
    CHECK(cJSON_HasObjectItem(cJSON_GetObjectItemCaseSensitive(settings, "extraKnownMarketplaces"), "spisor") ==
          is_there);
    cJSON_Delete(settings);
}

static void over_the_entry_of_1_15_0_what_is_the_users_stays(void) {
    host_world world;
    start_claude_world(&world, "earlier");
    write_in(world.base.user, ".claude/settings.json", USERS_SETTINGS);
    list_earlier_loader(&world.base);
    write_catalog(&world.base);
    install_earlier_loader(&world);
    char *earlier = text_in(world.base.state, HOOKS);
    expect_contains(earlier, "\"spisor-host\"", "the hooks of 1.15.0 start spisor-host");
    char *settings = text_in(world.base.user, ".claude/settings.json");
    cJSON_DeleteItemFromObjectCaseSensitive(world.base.items, CLAUDE_LOADER);
    list_loader_program(&world.base);
    write_catalog(&world.base);
    expect_install(&world, NULL, 0, NULL, "the program");
    char *hooks = text_in(world.base.state, HOOKS);
    CHECK(hooks != NULL && strstr(hooks, "\"spisor-host\"") == NULL);
    expect_contains(hooks, "\"" CLAUDE_LOADER "\"", "the hooks start the loader itself");
    char *after = text_in(world.base.user, ".claude/settings.json");
    check_text(after, settings, "the settings to the last space");
    expect_contains(after, "\n\t\"model\": \"sonnet\",\n", "as the user wrote them");
    expect_settings(&world, 1, "after the program");
    spisor_memory_release(earlier);
    spisor_memory_release(settings);
    spisor_memory_release(hooks);
    spisor_memory_release(after);
    remove_loader(&world);
    expect_settings(&world, 0, "after the removal");
    CHECK(!exists_in(world.base.state, "entries/" CLAUDE_LOADER));
    finish_world(&world);
}

static void a_cc_of_someone_else_is_left_until_the_user_says_otherwise(void) {
    host_world world;
    start_claude_world(&world, "foreign");
    char *foreign = runtime_joined(world.bin, "cc" EXECUTABLE_ENDING);
    copy_file(FAKE_APPLICATION_PATH, foreign);
    list_loader_program(&world.base);
    write_catalog(&world.base);
    expect_install(&world, NULL, 0, "install again with --take-command naming it to take it over",
                   "the name is said to be taken");
    expect_commands(&world, 0);
    expect_install(&world, "cc", 0, NULL, "once the user named it");
    expect_commands(&world, 1);
    remove_loader(&world);
    CHECK(!exists_in(world.base.state, "bin/cc" EXECUTABLE_ENDING));
    CHECK(spisor_probe_file(foreign) == SPISOR_FILE_PRESENT);
    spisor_memory_release(foreign);
    finish_world(&world);
}

static void without_claude_code_the_install_says_so(void) {
    host_world world;
    start_claude_world(&world, "missing");
    char *claude = runtime_joined(world.bin, "claude" EXECUTABLE_ENDING);
    CHECK(remove(claude) == 0);
    list_loader_program(&world.base);
    write_catalog(&world.base);
    expect_install(&world, NULL, 0, "Claude Code was not found on your PATH", "without Claude Code");
    cJSON *registration = registration_in(&world, CLAUDE_LOADER);
    CHECK(registration == NULL);
    cJSON_Delete(registration);
    spisor_memory_release(claude);
    finish_world(&world);
}

/** Expects an install with variable set to a relative path to fail with the reason and the fix of the loader. */
static void expect_home_refused(host_world *world, const char *variable, const char *reason, const char *fix) {
    char *index = index_path_of(&world->base);
    const char *arguments[] = {"install", "--catalog", index, "--host", CLAUDE_LOADER, NULL};
    cJSON *environment = world_environment_with_path(world, world->bin);
    cJSON *list = strings_of(arguments);
    program run;
    cJSON_DeleteItemFromObject(environment, variable);
    cJSON_AddStringToObject(environment, variable, "claude");
    prepare_program(&run, world->streams, variable);
    program_start(&run, SPISOR_HOST_PATH, list, environment, world->base.root, 1);
    CHECK(program_finish(&run, 120000) == 1);
    expect_contains(run.out, reason, variable);
    expect_contains(run.out, fix, variable);
    program_free(&run);
    cJSON_Delete(list);
    cJSON_Delete(environment);
    spisor_memory_release(index);
}

static void a_home_that_names_no_folder_is_the_reason_of_the_install(void) {
    host_world world;
    start_claude_world(&world, "relative");
    list_loader_program(&world.base);
    write_catalog(&world.base);
    expect_home_refused(&world, "CLAUDE_CONFIG_DIR",
                        "\"message\": \"CLAUDE_CONFIG_DIR is \\\"claude\\\", which is a relative path\"",
                        "\"fix\": \"set CLAUDE_CONFIG_DIR to an absolute path, or unset it\"");
    finish_world(&world);
}

static void an_install_cut_short_is_finished_by_the_next(void) {
    static const char *const STEPS[] = {"recorded", "read", "registered", "settled"};
    for (size_t index = 0; index < sizeof STEPS / sizeof *STEPS; index++) {
        host_world world;
        start_claude_world(&world, STEPS[index]);
        write_in(world.base.user, ".claude/settings.json", USERS_SETTINGS);
        list_loader_program_at(&world.base, LOADER_STOPPED_PATH);
        write_catalog(&world.base);
        world.stops_at = STEPS[index];
        expect_install(&world, NULL, 1, NULL, STEPS[index]);
        world.stops_at = NULL;
        expect_settings(&world, strcmp(STEPS[index], "settled") == 0, STEPS[index]);
        expect_install(&world, NULL, 0, NULL, "the next install");
        expect_commands(&world, 1);
        expect_settings(&world, 1, "after the next install");
        remove_loader(&world);
        expect_settings(&world, 0, "after the removal");
        finish_world(&world);
    }
}

static void where_the_vendors_installer_put_it_it_is_found(void) {
    host_world world;
    start_claude_world(&world, "vendors");
    char *claude = runtime_joined(world.bin, "claude" EXECUTABLE_ENDING);
    CHECK(remove(claude) == 0);
    write_in(world.base.user, ".local/bin/claude" EXECUTABLE_ENDING, "what the vendor installed");
    list_loader_program(&world.base);
    write_catalog(&world.base);
    expect_install(&world, NULL, 0, NULL, "Claude Code in the vendor's folder");
    cJSON *registration = registration_in(&world, CLAUDE_LOADER);
    CHECK(registration != NULL);
    cJSON_Delete(registration);
    remove_loader(&world);
    spisor_memory_release(claude);
    finish_world(&world);
}

int main(void) {
    user_path_guard guard;
    guard_user_path(&guard);
    over_the_entry_of_1_15_0_what_is_the_users_stays();
    a_cc_of_someone_else_is_left_until_the_user_says_otherwise();
    without_claude_code_the_install_says_so();
    a_home_that_names_no_folder_is_the_reason_of_the_install();
    an_install_cut_short_is_finished_by_the_next();
    where_the_vendors_installer_put_it_it_is_found();
    expect_user_path_unchanged(&guard);
    return check_summary("register_test");
}
