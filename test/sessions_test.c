#include "asking.h"
#include "sessions.h"

/** @file The open sessions a page shows, from what Claude Code 2.1.358 said and what its docs say of the others. */

#define RECORDED                                                                                                       \
    "[{\"id\":\"afa945ce-4997-4193-90d7-ef987be04045\",\"name\":\"orchard-84\",\"folder\":\"/home/node/orchard\","    \
    "\"isBackground\":false,\"state\":\"idle\",\"waitsFor\":null,\"startedAt\":1798209912002,\"open\":null}]"

static spisor_program_answer ask_sessions(const asking_page *page) {
    return answer_to(page, &CLAUDE_SESSIONS_QUESTION, NULL);
}

static void a_session_open_elsewhere_tells_where(void) {
    asking_page page;
    open_page(&page, "sessions");
    answer_as_recorded(&page, "agents.out", "agents.json");
    spisor_program_answer answer = ask_sessions(&page);
    expect_json(answer.value, RECORDED, "an open session");
    spisor_program_free_answer(&answer);
    write_text(page.folder, "agents.out", "[]\n");
    answer = ask_sessions(&page);
    CHECK(answer.state == SPISOR_PROGRAM_ANSWERED);
    expect_json(answer.value, "[]", "none");
    spisor_program_free_answer(&answer);
    char *calls = read_text(page.folder, "calls");
    check_text(calls, "agents --json --all\nagents --json --all\n", "the command");
    spisor_memory_release(calls);
    close_page(&page);
}

/** Expects the one session told, JSON of Claude Code's, to have state, waits_for and open. */
static void expect_session(const asking_page *page, const char *told, const char *state, const char *waits_for,
                           const char *open) {
    write_text(page->folder, "agents.out", told);
    spisor_program_answer answer = ask_sessions(page);
    const cJSON *session = cJSON_GetArrayItem(answer.value, 0);
    expect_json(member(session, "state"), state, told);
    expect_json(member(session, "waitsFor"), waits_for, told);
    expect_json(member(session, "open"), open, told);
    spisor_program_free_answer(&answer);
}

static void a_waiting_session_says_what_for_in_words(void) {
    asking_page page;
    open_page(&page, "waiting");
    expect_session(&page, "[{\"kind\":\"interactive\",\"status\":\"waiting\",\"waitingFor\":\"permission prompt\"}]",
                   "\"waiting\"", "\"your permission\"", "null");
    expect_session(&page, "[{\"kind\":\"interactive\",\"status\":\"waiting\",\"waitingFor\":\"a new thing\"}]",
                   "\"waiting\"", "\"a new thing\"", "null");
    expect_session(&page, "[{\"kind\":\"background\",\"id\":\"7c5\",\"state\":\"blocked\",\"status\":\"idle\"}]",
                   "\"waiting\"", "null", "[\"attach\",\"7c5\"]");
    close_page(&page);
}

static void one_in_the_background_can_be_brought_here(void) {
    asking_page page;
    open_page(&page, "background");
    expect_session(&page, "[{\"kind\":\"background\",\"id\":\"7c5\",\"state\":\"working\",\"status\":\"idle\"}]",
                   "\"busy\"", "null", "[\"attach\",\"7c5\"]");
    expect_session(&page, "[{\"kind\":\"background\",\"id\":\"7c5\",\"state\":\"done\"}]", "\"done\"", "null",
                   "[\"attach\",\"7c5\"]");
    expect_session(&page, "[{\"kind\":\"background\",\"state\":\"resting\"}]", "null", "null", "null");
    close_page(&page);
}

static void what_is_no_list_is_a_failure(void) {
    asking_page page;
    open_page(&page, "no-sessions");
    write_text(page.folder, "agents.err", "error: unknown option '--json'\n");
    write_text(page.folder, "agents.code", "1");
    spisor_program_answer answer = ask_sessions(&page);
    expect_failure(&answer, "unknown option '--json'", "a version without it");
    spisor_program_free_answer(&answer);
    write_text(page.folder, "agents.out", "{}");
    answer = ask_sessions(&page);
    expect_failure(&answer, "did not answer with a list", "another form");
    spisor_program_free_answer(&answer);
    close_page(&page);
}

static void an_earlier_session_is_one_that_is_not_open(void) {
    cJSON *seen = cJSON_Parse("[{\"id\":\"a\",\"title\":\"pears\"},{\"id\":\"b\",\"title\":null}]");
    cJSON *open = cJSON_Parse("[{\"id\":null},{\"id\":\"a\"}]");
    cJSON *earlier = earlier_sessions(seen, open);
    expect_json(earlier, "[{\"id\":\"b\",\"title\":null,\"open\":[\"--resume\",\"b\"]}]", "beside an open one");
    cJSON_Delete(earlier);
    earlier = earlier_sessions(seen, NULL);
    CHECK(cJSON_GetArraySize(earlier) == 2);
    cJSON_Delete(earlier);
    cJSON_Delete(open);
    cJSON_Delete(seen);
}

int main(void) {
    a_session_open_elsewhere_tells_where();
    a_waiting_session_says_what_for_in_words();
    one_in_the_background_can_be_brought_here();
    what_is_no_list_is_a_failure();
    an_earlier_session_is_one_that_is_not_open();
    return check_summary("sessions_test");
}
