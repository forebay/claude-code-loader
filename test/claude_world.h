#ifndef CLAUDE_WORLD_H
#define CLAUDE_WORLD_H

#include "native_host_fixture.h"

/** @file A scratch machine whose catalog has this loader, with a stand-in for Claude Code on its PATH. */

#define CLAUDE_LOADER "claude-code-loader"
#define CLAUDE_LOADER_VERSION "2.0.0"
#define EARLIER_VERSION "1.15.0"
#define FRONT_DOOR "claude-code-proxy"

static inline char *whole_file(const char *path) {
    size_t length = 0;
    return (char *)spisor_read_file_reporting(path, &length, &(spisor_read_outcome){SPISOR_READ_FAILED});
}

static inline cJSON *whole_json(const char *path) {
    char *text = whole_file(path);
    cJSON *json = text == NULL ? NULL : json_of(text, strlen(text));
    CHECK(json != NULL);
    spisor_memory_release(text);
    return json;
}

/** Lists a library built here beside its declaration. */
static inline void list_real_library(install_base *base, const char *id, const char *declaration, const char *binary,
                                     const char *name) {
    char *text = whole_file(declaration);
    cJSON *item = catalog_item(base, id, "library", NULL, "1.0.0");
    list_file(base, item, id, "1.0.0", "library.json", text, 1);
    list_platform_copy(base, item, id, "1.0.0", name, binary);
    spisor_memory_release(text);
}

/** Lists the program at path as the loader, called what its own host.json says. */
static inline void list_loader_program_at(install_base *base, const char *path) {
    char core[256];
    cJSON *manifest = whole_json(LOADER_MANIFEST_PATH);
    static const char *const LISTED[3] = {"id", "version", "label"};
    for (int index = 0; index < 3; index++) {
        cJSON_DeleteItemFromObjectCaseSensitive(manifest, LISTED[index]);
    }
    char *members = cJSON_PrintUnformatted(manifest);
    members[strlen(members) - 1] = '\0';
    list_native_program(base, CLAUDE_LOADER, CLAUDE_LOADER_VERSION, "Claude Code", path, members + 1);
    snprintf(core, sizeof core, "%s/%s", runtime_platform_key(), WEIVEL_CORE_NAME);
    list_platform_copy(base, cJSON_GetObjectItemCaseSensitive(base->items, CLAUDE_LOADER), CLAUDE_LOADER, CLAUDE_LOADER_VERSION, core,
                       WEIVEL_CORE_PATH);
    cJSON_free(members);
    cJSON_Delete(manifest);
}

static inline void list_loader_program(install_base *base) {
    list_loader_program_at(base, LOADER_PATH);
}

/** Lists the loader as it was up to 1.15.0, a description of Claude Code that spisor-host ran. */
static inline void list_earlier_loader(install_base *base) {
    cJSON *standard = whole_json(LOADER_STANDARD_PATH);
    cJSON *application = cJSON_DetachItemFromObjectCaseSensitive(standard, "application");
    list_loader_requiring(base, CLAUDE_LOADER, EARLIER_VERSION, application, "[\"cc\", \"ccl\", \"claude-code-loader\"]", 1,
                          "[]", "[\"" FRONT_DOOR "\"]");
    cJSON_Delete(standard);
}

static inline void start_claude_world(host_world *world, const char *label) {
    start_world_at(world, "claude", label);
    expect_scratch_places(world);
    char *claude = runtime_joined(world->bin, "claude" EXECUTABLE_ENDING);
    copy_file(FAKE_APPLICATION_PATH, claude);
    spisor_memory_release(claude);
    list_native_world(&world->base);
    list_real_library(&world->base, "runtime", RUNTIME_DECLARATION_PATH, RUNTIME_PATH, RUNTIME_BINARY_NAME);
    list_real_library(&world->base, "forebay-library", FOREBAY_LIBRARY_DECLARATION_PATH, FOREBAY_LIBRARY_PATH,
                      FOREBAY_LIBRARY_NAME);
    list_real_library(&world->base, "terminal-pages", STAND_IN_TERMINAL_DECLARATION_PATH, STAND_IN_TERMINAL_PATH,
                      STAND_IN_TERMINAL_NAME);
    list_plugin(&world->base, FRONT_DOOR, "1.0.0", "fixture-one");
}

/** Expects the install with arguments to end with code and to say said. */
static inline void expect_answer(host_world *world, const char *const *arguments, int code, const char *said, const char *label) {
    program run;
    int answered = world_run(world, &run, arguments, NULL);
    int is_said = said == NULL || strstr(run.err, said) != NULL || strstr(run.out, said) != NULL;
    if (answered != code || !is_said) {
        fprintf(stderr, "%s: install answered %d, expected %d and \"%s\":\n%s\n%s\n", label, answered, code,
                said == NULL ? "" : said, run.out, run.err);
        check_failures++;
    }
    program_free(&run);
}

/** Expects an install of the loader, taking the command taken unless it is NULL, to end with code and to say said. */
static inline void expect_install(host_world *world, const char *taken, int code, const char *said, const char *label) {
    char *index = index_path_of(&world->base);
    const char *arguments[] = {"install", "--catalog", index, "--host", CLAUDE_LOADER, "--take-command", taken, NULL};
    if (taken == NULL) {
        arguments[5] = NULL;
    }
    expect_answer(world, arguments, code, said, label);
    spisor_memory_release(index);
}

/** Installs what the catalog has, where the application of the earlier loader is found on the PATH and not chosen. */
static inline void install_earlier_loader(host_world *world) {
    char *index = index_path_of(&world->base);
    const char *arguments[] = {"install", "--catalog", index, NULL};
    expect_answer(world, arguments, 0, NULL, "version " EARLIER_VERSION);
    spisor_memory_release(index);
}

static inline void remove_loader(host_world *world) {
    const char *arguments[] = {"remove", CLAUDE_LOADER, NULL};
    program run;
    int answered = world_run(world, &run, arguments, NULL);
    if (answered != 0) {
        fprintf(stderr, "remove answered %d:\n%s\n%s\n", answered, run.out, run.err);
        check_failures++;
    }
    program_free(&run);
}

#endif
