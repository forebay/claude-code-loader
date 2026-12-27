#include "native_host_fixture.h"

#include "claude_world.h"
#include <stdlib.h>
#include <time.h>
#ifndef _WIN32
#include <sys/wait.h>
#endif

/** @file The hook of a session's start, run by the starter the installed entry names, as Claude Code runs it. */

#define RECORD "hosts/" CLAUDE_LOADER "/sessions.json"
#define NO_INPUT ""

static double clock_milliseconds(void) {
#ifdef _WIN32
    LARGE_INTEGER now, rate;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&rate);
    return (double)now.QuadPart * 1000 / (double)rate.QuadPart;
#else
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (double)now.tv_sec * 1000 + (double)now.tv_nsec / 1e6;
#endif
}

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
#ifndef _WIN32
    siginfo_t ended;
    CHECK(waitid(P_PID, (id_t)run.child.pid, &ended, WEXITED | WNOWAIT) == 0);
#endif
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

static int by_size(const void *a, const void *b) { double d = *(const double *)a - *(const double *)b; return d < 0 ? -1 : d > 0; }
#define RUNS 60
static void time_it(host_world *world, const char *event, const char *input) {
    double took[RUNS];
    for (int run = 0; run < RUNS; run++) {
        double from = clock_milliseconds();
        run_hook(world, event, input);
        took[run] = clock_milliseconds() - from;
    }
    double first = took[0];
    qsort(took, RUNS, sizeof *took, by_size);
    printf("%s: first %.1f, least %.1f, median %.1f, 95th %.1f, most %.1f ms\n", event, first, took[0], took[RUNS / 2], took[RUNS * 95 / 100], took[RUNS - 1]);
}
int main(void) {
    host_world world;
    start_claude_world(&world, "hooktime");
    list_loader_program(&world.base);
    write_catalog(&world.base);
    expect_install(&world, NULL, 0, NULL, "the program");
    char *input = input_holding(&world, "{\"session_id\":\"a1\",\"cwd\":\"/orchard\",\"model\":\"opus\"}\n");
    time_it(&world, "of-a-later-version", input);
    time_it(&world, "session-start", input);
    remove_loader(&world);
    spisor_memory_release(input);
    finish_world(&world);
    return check_summary("hook_time");
}
