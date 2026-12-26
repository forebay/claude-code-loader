#include "native_host_fixture.h"

#include "claude_world.h"

/** @file The hook of a session's start, run by the starter the installed entry names, as Claude Code runs it. */

#define RECORD "hosts/" CLAUDE_LOADER "/sessions.json"
#define NO_INPUT ""

/** Runs the hook for event with what the file at input holds; what it answers and says is expected to be nothing. */
static void run_hook(host_world *world, const char *event, const char *input) {
    program run;
    char *starter = runtime_joined(world->base.cache, "boot/spisor-boot" EXECUTABLE_ENDING);
    const char *arguments[] = {CLAUDE_LOADER, "hook", event, NULL};
    cJSON *list = strings_of(arguments);
    cJSON *environment = world_environment_with_path(world, world->bin);
    prepare_program(&run, world->streams, "hook");
    snprintf(run.in_path, sizeof run.in_path, "%s", input);
    program_start(&run, starter, list, environment, world->base.root, 1);
    CHECK(program_finish(&run, 60000) == 0);
    check_text(run.out, "", "what Claude Code would add to the session");
    check_text(run.err, "", "what Claude Code would show");
    program_free(&run);
    cJSON_Delete(environment);
    cJSON_Delete(list);
    spisor_memory_release(starter);
}

static char *input_holding(const host_world *world, const char *text) {
    write_in(world->base.root, "told.json", text);
    return runtime_joined(world->base.root, "told.json");
}

static void a_start_is_recorded_and_nothing_is_said(void) {
    host_world world;
    start_claude_world(&world, "hook");
    list_loader_program(&world.base);
    write_catalog(&world.base);
    expect_install(&world, NULL, 0, NULL, "the program");
    char *input = input_holding(&world, "{\"session_id\":\"a1\",\"transcript_path\":\"/t\",\"cwd\":\"/orchard\","
                                        "\"hook_event_name\":\"SessionStart\",\"model\":\"opus\"}\n");
    run_hook(&world, "session-start", input);
    char *record = text_in(world.base.state, RECORD);
    expect_contains(record, "[{\"id\":\"a1\",\"folder\":\"/orchard\",\"seenAt\":", "the record");
    CHECK(record != NULL && strstr(record, "/t\"") == NULL);
    run_hook(&world, "session-start", NO_INPUT);
    run_hook(&world, "of-a-later-version", input);
    spisor_memory_release(input);
    input = input_holding(&world, "{\"session_id\":");
    run_hook(&world, "session-start", input);
    char *after = text_in(world.base.state, RECORD);
    check_text(after, record, "what tells no session changes nothing");
    remove_loader(&world);
    CHECK(!exists_in(world.base.state, RECORD));
    spisor_memory_release(after);
    spisor_memory_release(record);
    spisor_memory_release(input);
    finish_world(&world);
}

int main(void) {
    user_path_guard guard;
    guard_user_path(&guard);
    a_start_is_recorded_and_nothing_is_said();
    expect_user_path_unchanged(&guard);
    return check_summary("hook_test");
}
