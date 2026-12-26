#include "allocation_failure.h"
#include "asking.h"
#include "auto_mode.h"
#include "login.h"
#include "plugins.h"
#include "servers.h"
#include "sessions.h"
#include "sessions_seen.h"
#include "spisor/json_allocation.h"
#include "start_settings.h"
#include "version.h"

/** @file Memory running out at each allocation of what reads for the pages: no answer, no refusal and nothing kept. */

typedef struct reading {
    const char *label;
    cJSON *(*read)(const claude_place *place, char *said, cJSON **refusal);
    char *said;
} reading;

static cJSON *read_with(const claude_question *question, const claude_place *place, char *said, cJSON **refusal) {
    char nothing[1] = "";
    cli_quiet_answer answer = {0, said, 0, nothing, 0};
    return question->read(place, &answer, refusal);
}

#define READER(name, question)                                                                                         \
    static cJSON *name(const claude_place *place, char *said, cJSON **refusal) {                                       \
        return read_with(&(question), place, said, refusal);                                                           \
    }
READER(read_version, CLAUDE_VERSION_QUESTION)
READER(read_login, CLAUDE_LOGIN_QUESTION)
READER(read_sessions, CLAUDE_SESSIONS_QUESTION)
READER(read_plugins, CLAUDE_PLUGINS_QUESTION)
READER(read_change, CLAUDE_PLUGIN_CHANGE)
READER(read_check, CLAUDE_SERVER_CHECK)
READER(read_auto_mode, CLAUDE_AUTO_MODE_QUESTION)

static cJSON *read_servers(const claude_place *place, char *said, cJSON **refusal) {
    (void)said;
    return claude_servers(place, refusal);
}

static cJSON *read_start(const claude_place *place, char *said, cJSON **refusal) {
    (void)said;
    return start_settings(place->environment, refusal);
}

static cJSON *read_seen(const claude_place *place, char *said, cJSON **refusal) {
    (void)said;
    (void)refusal;
    return sessions_seen(place->directory);
}

/** Reads a copy of what was said, since a reader may cut it, with the given allocation failing; 0 once none failed. */
static int read_failing(const reading *reading, const claude_place *place, allocation_failure_mode mode, uint64_t attempt) {
    char *said = spisor_memory_duplicate_text(reading->said);
    int64_t blocks = spisor_memory_live_blocks();
    cJSON *refusal = NULL;
    fail_allocation(mode, attempt);
    cJSON *value = reading->read(place, said, &refusal);
    int has_failed = spisor_memory_failed();
    spisor_memory_fail_at(0);
    if (has_failed ? value != NULL || refusal != NULL : value == NULL) {
        fprintf(stderr, "%s, failing allocation %llu%s: %s\n", reading->label, (unsigned long long)attempt,
                allocation_failure_mode_name(mode), value != NULL ? "an answer" : "a refusal or none");
        check_failures++;
    }
    cJSON_Delete(value);
    cJSON_Delete(refusal);
    if (spisor_memory_live_blocks() != blocks) {
        fprintf(stderr, "%s, failing allocation %llu: %d blocks are kept\n", reading->label, (unsigned long long)attempt,
                (int)(spisor_memory_live_blocks() - blocks));
        check_failures++;
    }
    spisor_memory_release(said);
    return has_failed;
}

static void every_reader_answers_whole_or_not(allocation_failure_mode mode) {
    asking_page page;
    open_page(&page, "memory");
    cJSON_AddStringToObject(page.environment, "CLAUDE_CONFIG_DIR", page.folder);
    char *state = read_text(RECORDED_FOLDER, "state.json");
    write_text(page.folder, ".claude.json", state);
    write_text(page.folder, "settings.json", "{\"model\":\"opus\"}");
    write_text(page.folder, "sessions.json", "[{\"id\":\"a\",\"folder\":\"/one\",\"seenAt\":1}]");
    reading readings[] = {{"version", read_version, spisor_memory_duplicate_text("2.1.358 (Claude Code)")},
                          {"login", read_login, read_text(RECORDED_FOLDER, "auth-status.json")},
                          {"sessions", read_sessions, read_text(RECORDED_FOLDER, "agents.json")},
                          {"plugins", read_plugins, read_text(RECORDED_FOLDER, "plugins.json")},
                          {"plugin", read_change, read_text(RECORDED_FOLDER, "plugin-install-command.txt")},
                          {"check", read_check, read_text(RECORDED_FOLDER, "servers.txt")},
                          {"auto mode", read_auto_mode, read_text(RECORDED_FOLDER, "auto-mode-config-two-of-each.json")},
                          {"servers", read_servers, spisor_memory_duplicate_text("")},
                          {"start", read_start, spisor_memory_duplicate_text("")},
                          {"seen", read_seen, spisor_memory_duplicate_text("")}};
    for (size_t index = 0; index < sizeof readings / sizeof *readings; index++) {
        int failures = check_failures;
        uint64_t attempt = 1;
        while (check_failures < failures + 5 && read_failing(&readings[index], &page.place, mode, attempt)) {
            attempt++;
        }
        CHECK(attempt > 1);
        spisor_memory_release(readings[index].said);
    }
    spisor_memory_release(state);
    close_page(&page);
}

int main(void) {
    spisor_json_use_library_allocator();
    in_every_failure_mode(every_reader_answers_whole_or_not);
    return check_summary("out_of_memory_test");
}
