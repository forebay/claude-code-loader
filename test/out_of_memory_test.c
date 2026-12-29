#include "allocation_failure.h"
#include "application.h"
#include "asking.h"
#include "auto_mode.h"
#include "environment/session.h"
#include "login.h"
#include "plugins.h"
#include "servers.h"
#include "sessions.h"
#include "sessions_seen.h"
#include "spisor/json_allocation.h"
#include "start_settings.h"
#include "told_at_launch.h"
#include "told_lines.h"
#include "version.h"

/** @file Memory running out at each allocation of what reads for the pages: no answer, no refusal and nothing kept. */

typedef struct reading {
    const char *label;
    cJSON *(*read)(const spisor_program_asked_place *place, char *said, cJSON **refusal);
    char *said;
} reading;

static cJSON *read_with(const spisor_program_question *question, const spisor_program_asked_place *place, char *said,
                        cJSON **refusal) {
    char nothing[1] = "";
    cli_quiet_answer answer = {.output = said, .errors = nothing};
    return question->read(place, &answer, refusal);
}

#define READER(name, question)                                                                                         \
    static cJSON *name(const spisor_program_asked_place *place, char *said, cJSON **refusal) {                                       \
        return read_with(&(question), place, said, refusal);                                                           \
    }
READER(read_version, CLAUDE_VERSION_QUESTION)
READER(read_login, CLAUDE_LOGIN_QUESTION)
READER(read_sessions, CLAUDE_SESSIONS_QUESTION)
READER(read_plugins, CLAUDE_PLUGINS_QUESTION)
READER(read_change, CLAUDE_PLUGIN_CHANGE)
READER(read_check, CLAUDE_SERVER_CHECK)
READER(read_auto_mode, CLAUDE_AUTO_MODE_QUESTION)

static cJSON *read_servers(const spisor_program_asked_place *place, char *said, cJSON **refusal) {
    (void)said;
    const claude_session session = {.environment = place->environment, .folder = place->directory};
    return claude_servers(&session, place->binary, NULL, refusal);
}

/** Reads the lines of a launch that said holds. */
static cJSON *read_told_lines(const spisor_program_asked_place *place, char *said, cJSON **refusal) {
    (void)place;
    (void)refusal;
    cJSON *environment = cJSON_CreateObject();
    int is_whole = cJSON_AddStringToObject(environment, TOLD_LINES_VARIABLE, said) != NULL;
    char *answer = is_whole ? told_at_launch(environment) : NULL;
    cJSON *read = answer == NULL ? NULL : cJSON_CreateString(answer);
    cJSON_free(answer);
    cJSON_Delete(environment);
    return read;
}

static cJSON *read_start(const spisor_program_asked_place *place, char *said, cJSON **refusal) {
    (void)said;
    return start_settings(place->environment, refusal);
}

static cJSON *read_seen(const spisor_program_asked_place *place, char *said, cJSON **refusal) {
    (void)said;
    return sessions_seen(place->directory, refusal);
}

/** Reads the choices of models that said holds. */
static cJSON *read_auto_mode_check(const spisor_program_asked_place *place, char *said, cJSON **refusal) {
    (void)place;
    (void)refusal;
    spisor_memory_suspend_failures(1);
    cJSON *choices = cJSON_Parse(said);
    spisor_memory_suspend_failures(0);
    cJSON *check = auto_mode_check(choices, &MODEL_CLAUDE_LOGIN);
    cJSON_Delete(choices);
    return check;
}

static cJSON *read_application(const spisor_program_asked_place *place, char *said, cJSON **refusal) {
    (void)said;
    (void)refusal;
    return application_state(NULL, 0, NULL, place->environment);
}

#define SETTINGS_BEFORE "{\"model\":\"opus\",\"kept\":[1]}"
#define SETTINGS_AFTER "{\"model\":\"haiku\",\"kept\":[1]}"

static cJSON *change_model(const spisor_program_asked_place *place, char *said, cJSON **refusal) {
    (void)said;
    spisor_memory_suspend_failures(1);
    write_text(place->directory, "settings.json", SETTINGS_BEFORE);
    spisor_memory_suspend_failures(0);
    cJSON *answer = change_start_setting(place->environment, START_MODEL, "opus", "haiku", refusal);
    spisor_memory_suspend_failures(1);
    char *text = read_text(place->directory, "settings.json");
    CHECK(text != NULL && strcmp(text, answer == NULL && strcmp(text, SETTINGS_BEFORE) == 0 ? SETTINGS_BEFORE : SETTINGS_AFTER) == 0);
    spisor_memory_release(text);
    spisor_memory_suspend_failures(0);
    return answer;
}

/** Reads a copy of what was said, since a reader may cut it, with the given allocation failing; 0 once none failed. */
static int read_failing(const reading *reading, const spisor_program_asked_place *place, allocation_failure_mode mode,
                        uint64_t attempt) {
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
                          {"check of auto mode", read_auto_mode_check,
                           spisor_memory_duplicate_text("{\"slots\":[{\"name\":\"sonnet\",\"stored\":[],\"answeredBy\":\"model\","
                                                        "\"model\":\"big\",\"answer\":\"Big One\"}]}")},
                          {"servers", read_servers, spisor_memory_duplicate_text("")},
                          {"lines of the launch", read_told_lines, spisor_memory_duplicate_text("[\"a\",\"b\"]")},
                          {"start", read_start, spisor_memory_duplicate_text("")},
                          {"seen", read_seen, spisor_memory_duplicate_text("")},
                          {"change of a setting", change_model, spisor_memory_duplicate_text("")},
                          {"application", read_application, spisor_memory_duplicate_text("")}};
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

#define RECORD_BEFORE "[{\"id\":\"a\",\"folder\":\"/one\",\"seenAt\":1,\"model\":null,\"title\":null}]"
#define RECORD_AFTER                                                                                                   \
    "[{\"id\":\"b\",\"folder\":\"/two\",\"seenAt\":2,\"model\":null,\"title\":null},"                                        \
    "{\"id\":\"a\",\"folder\":\"/one\",\"seenAt\":1,\"model\":null,\"title\":null}]"

/** Expects the record of folder to be whole, as before a session or with it, and with it once no allocation failed. */
static void expect_record(const char *folder, int has_failed, uint64_t attempt) {
    char *record = read_text(folder, "sessions.json");
    if (record == NULL || (strcmp(record, RECORD_AFTER) != 0 && (!has_failed || strcmp(record, RECORD_BEFORE) != 0))) {
        fprintf(stderr, "a session, failing allocation %llu: the record is %s\n", (unsigned long long)attempt,
                record == NULL ? "gone" : record);
        check_failures++;
    }
    spisor_memory_release(record);
}

static void a_record_is_written_whole_or_left(allocation_failure_mode mode) {
    char *folder = new_folder("memory-record");
    cJSON *told = cJSON_Parse("{\"session_id\":\"b\",\"cwd\":\"/two\"}");
    int has_failed = 1;
    for (uint64_t attempt = 1; has_failed && check_failures < 5; attempt++) {
        write_text(folder, "sessions.json", RECORD_BEFORE);
        int64_t blocks = spisor_memory_live_blocks();
        fail_allocation(mode, attempt);
        see_session(folder, told, 2);
        has_failed = spisor_memory_failed();
        spisor_memory_fail_at(0);
        CHECK(spisor_memory_live_blocks() == blocks);
        expect_record(folder, has_failed, attempt);
    }
    cJSON_Delete(told);
    spisor_memory_release(folder);
}

/** Runs the vendor's command with the given allocation failing, and expects it to say truly whether it ran; 0 once none failed. */
static int run_failing(const asking_page *page, const cJSON *command, allocation_failure_mode mode, uint64_t attempt) {
    int64_t blocks = spisor_memory_live_blocks();
    int exit_code = -1;
    cJSON *refusal = NULL;
    fail_allocation(mode, attempt);
    int is_run = run_application_command(command, "claude update", page->environment, &exit_code, &refusal);
    int has_failed = spisor_memory_failed();
    spisor_memory_fail_at(0);
    CHECK(is_run || has_failed);
    CHECK(has_file(page->folder, "calls") == is_run);
    CHECK(is_run ? exit_code == 0 && refusal == NULL : exit_code == -1);
    if (is_run) {
        remove_text(page->folder, "calls");
    }
    cJSON_Delete(refusal);
    CHECK(spisor_memory_live_blocks() == blocks);
    return has_failed;
}

static void a_command_says_truly_whether_it_ran(allocation_failure_mode mode) {
    asking_page page;
    open_page(&page, "memory-command");
    cJSON *version = cJSON_Parse("{\"version\":\"2.1.99\",\"isSupported\":false}");
    cJSON *state = application_state(FAKE_CLAUDE_PATH, 0, version, page.environment);
    uint64_t attempt = 1;
    while (check_failures < 5 && run_failing(&page, member(state, "command"), mode, attempt)) {
        attempt++;
    }
    CHECK(attempt > 1);
    cJSON_Delete(state);
    cJSON_Delete(version);
    close_page(&page);
}

/** How the asker's own thread fails, which cannot be armed from another. */
typedef struct thread_failure {
    allocation_failure_mode mode;
    uint64_t attempt;
    int has_failed;
} thread_failure;

static cJSON *read_failing_on_its_thread(const spisor_program_asked_place *place, const cli_quiet_answer *said,
                                         cJSON **refusal) {
    thread_failure *failure = place->context;
    fail_allocation(failure->mode, failure->attempt);
    cJSON *value = CLAUDE_VERSION_QUESTION.read(place, said, refusal);
    failure->has_failed = spisor_memory_failed();
    spisor_memory_fail_at(0);
    return value;
}

/** Asks with the given allocation failing on the thread that asks; 0 once none failed. */
static int ask_failing(const spisor_program_asked_place *place, allocation_failure_mode mode, uint64_t attempt) {
    int64_t blocks = spisor_memory_live_blocks();
    spisor_program_answer answer = {.state = SPISOR_PROGRAM_NOT_ASKED};
    fail_allocation(mode, attempt);
    spisor_program_asker *asker = spisor_program_open_asker(place, &CLAUDE_VERSION_QUESTION);
    CHECK(asker == NULL || spisor_program_ask(asker, NULL));
    int has_failed = spisor_memory_failed();
    spisor_memory_fail_at(0);
    if (asker != NULL) {
        answer = settled(asker);
        CHECK(has_failed ? answer.state == SPISOR_PROGRAM_ASKING_FAILED && answer.refusal == NULL
                         : answer.state == SPISOR_PROGRAM_ANSWERED);
    }
    CHECK(has_failed || asker != NULL);
    spisor_program_free_answer(&answer);
    spisor_program_close_asker(asker);
    CHECK(spisor_memory_live_blocks() == blocks);
    return has_failed;
}

/** Looks at an answer that is there with the given allocation failing; 0 once none failed. */
static int look_failing(spisor_program_asker *asker, allocation_failure_mode mode, uint64_t attempt) {
    spisor_program_answer answer;
    int64_t blocks = spisor_memory_live_blocks();
    fail_allocation(mode, attempt);
    int is_whole = spisor_program_look_at_answer(asker, &answer);
    int has_failed = spisor_memory_failed();
    spisor_memory_fail_at(0);
    CHECK(is_whole != has_failed);
    if (is_whole) {
        spisor_program_free_answer(&answer);
    }
    CHECK(spisor_memory_live_blocks() == blocks);
    return has_failed;
}

static void a_question_ends_without_memory(allocation_failure_mode mode) {
    asking_page page;
    open_page(&page, "memory-ask");
    write_text(page.folder, "version.out", "2.1.358 (Claude Code)\n");
    uint64_t attempt = 1;
    while (check_failures < 5 && ask_failing(&page.place, mode, attempt)) {
        attempt++;
    }
    CHECK(attempt > 1);
    spisor_program_asker *asker = spisor_program_open_asker(&page.place, &CLAUDE_VERSION_QUESTION);
    CHECK(spisor_program_ask(asker, NULL));
    spisor_program_answer answer = settled(asker);
    spisor_program_free_answer(&answer);
    for (attempt = 1; check_failures < 5 && look_failing(asker, mode, attempt); attempt++) {
    }
    CHECK(attempt > 1);
    spisor_program_close_asker(asker);
    close_page(&page);
}

static void an_answer_read_without_memory_is_a_failure(allocation_failure_mode mode) {
    asking_page page;
    spisor_program_question question = CLAUDE_VERSION_QUESTION;
    thread_failure failure = {mode, 1, 1};
    question.read = read_failing_on_its_thread;
    open_page(&page, "memory-read");
    write_text(page.folder, "version.out", "2.1.358 (Claude Code)\n");
    page.place.context = &failure;
    for (; failure.has_failed && check_failures < 5; failure.attempt++) {
        int64_t blocks = spisor_memory_live_blocks();
        spisor_program_answer answer = answer_to(&page, &question, NULL);
        CHECK(failure.has_failed ? answer.state == SPISOR_PROGRAM_ASKING_FAILED && answer.refusal == NULL
                                 : answer.state == SPISOR_PROGRAM_ANSWERED);
        spisor_program_free_answer(&answer);
        CHECK(spisor_memory_live_blocks() == blocks);
    }
    CHECK(failure.attempt > 2);
    close_page(&page);
}

int main(void) {
    spisor_json_use_library_allocator();
    in_every_failure_mode(every_reader_answers_whole_or_not);
    in_every_failure_mode(a_record_is_written_whole_or_left);
    in_every_failure_mode(a_command_says_truly_whether_it_ran);
    in_every_failure_mode(a_question_ends_without_memory);
    in_every_failure_mode(an_answer_read_without_memory_is_a_failure);
    return check_summary("out_of_memory_test");
}
