#include "asking.h"
#include "plugins.h"
#include "spisor/mutex.h"
#include "version.h"

/** @file One question of a page: that its answer is never mixed up with an earlier one, and that it can be left. */

static const char *const HUNG_WORDS[] = {"--version", NULL};
static const claude_question IMPATIENT = {.words = HUNG_WORDS, .timeout_milliseconds = 1500};
static const claude_question IMPATIENT_CHANGE = {.words = HUNG_WORDS, .timeout_milliseconds = 1500, .is_change = 1};

typedef struct bell {
    spisor_mutex lock;
    int rung;
} bell;

static void ring(void *context) {
    bell *bell = context;
    spisor_mutex_lock(&bell->lock);
    bell->rung++;
    spisor_mutex_unlock(&bell->lock);
}

static int times_rung(bell *bell) {
    spisor_mutex_lock(&bell->lock);
    int rung = bell->rung;
    spisor_mutex_unlock(&bell->lock);
    return rung;
}

static void wait_for(const asking_page *page, const char *name) {
    for (int waited = 0; waited < PATIENCE_MILLISECONDS && !has_file(page->folder, name); waited += 10) {
        wait_milliseconds(10);
    }
    CHECK(has_file(page->folder, name));
}

static void an_answer_comes_with_its_time(void) {
    asking_page page;
    bell bell = {SPISOR_MUTEX_INIT, 0};
    open_page(&page, "answered");
    page.place.changed = ring;
    page.place.context = &bell;
    write_text(page.folder, "version.out", "2.1.358 (Claude Code)\n");
    claude_asker *asker = claude_open_asker(&page.place, &CLAUDE_VERSION_QUESTION);
    claude_answer answer;
    CHECK(claude_look(asker, &answer));
    CHECK(answer.state == CLAUDE_NOT_ASKED && answer.value == NULL && answer.asked_at == 0);
    CHECK(claude_ask(asker, NULL));
    answer = settled(asker);
    expect_answered(&answer, "the first question");
    CHECK(answer.asked_at > 1700000000000 && answer.answered_at >= answer.asked_at);
    expect_json(answer.value, "{\"version\":\"2.1.358\",\"isSupported\":true}", "the version");
    claude_free_answer(&answer);
    claude_close_asker(asker);
    CHECK(times_rung(&bell) == 1);
    close_page(&page);
}

static void a_failure_shows_no_earlier_value_as_new(void) {
    asking_page page;
    open_page(&page, "failed");
    write_text(page.folder, "version.out", "2.1.358 (Claude Code)\n");
    claude_asker *asker = claude_open_asker(&page.place, &CLAUDE_VERSION_QUESTION);
    CHECK(claude_ask(asker, NULL));
    claude_answer first = settled(asker);
    expect_answered(&first, "the answer before a failure");
    write_text(page.folder, "version.out", "");
    write_text(page.folder, "version.err", "warming up\nno disk space left\n");
    write_text(page.folder, "version.code", "1");
    CHECK(claude_ask(asker, NULL));
    claude_answer second = settled(asker);
    expect_failure(&second, "claude --version failed: no disk space left", "after an answer");
    CHECK(second.answered_at == 0);
    CHECK(second.earlier != NULL && second.earlier_at == first.answered_at);
    claude_free_answer(&second);
    CHECK(claude_ask(asker, NULL));
    second = settled(asker);
    CHECK(second.earlier != NULL && second.earlier_at == first.answered_at);
    claude_free_answer(&second);
    claude_free_answer(&first);
    claude_close_asker(asker);
    close_page(&page);
}

static void one_question_is_asked_once_at_a_time(void) {
    asking_page page;
    open_page(&page, "once");
    write_text(page.folder, "version.hang", "");
    claude_asker *asker = claude_open_asker(&page.place, &CLAUDE_VERSION_QUESTION);
    CHECK(claude_ask(asker, NULL));
    wait_for(&page, "version.started");
    CHECK(!claude_ask(asker, NULL));
    claude_close_asker(asker);
    char *calls = read_text(page.folder, "calls");
    check_text(calls, "--version\n", "the calls");
    spisor_memory_release(calls);
    close_page(&page);
}

static void a_hung_command_is_left_and_asked_anew(void) {
    asking_page page;
    bell bell = {SPISOR_MUTEX_INIT, 0};
    open_page(&page, "hung");
    page.place.changed = ring;
    page.place.context = &bell;
    write_text(page.folder, "version.out", "2.1.358 (Claude Code)\n");
    write_text(page.folder, "version.hang", "");
    claude_asker *asker = claude_open_asker(&page.place, &CLAUDE_VERSION_QUESTION);
    claude_answer answer;
    CHECK(claude_ask(asker, NULL));
    wait_for(&page, "version.started");
    CHECK(claude_look(asker, &answer));
    CHECK(answer.state == CLAUDE_ASKING && answer.value == NULL);
    claude_free_answer(&answer);
    claude_leave(asker);
    CHECK(claude_look(asker, &answer));
    CHECK(answer.state == CLAUDE_NOT_ASKED && answer.refusal == NULL);
    CHECK(times_rung(&bell) == 0);
    remove_text(page.folder, "version.hang");
    CHECK(claude_ask(asker, NULL));
    answer = settled(asker);
    expect_answered(&answer, "asked anew");
    claude_free_answer(&answer);
    claude_close_asker(asker);
    close_page(&page);
}

static void a_command_that_takes_too_long_is_a_failure(void) {
    asking_page page;
    open_page(&page, "slow");
    write_text(page.folder, "version.hang", "");
    claude_answer answer = answer_to(&page, &IMPATIENT, NULL);
    expect_failure(&answer, "took longer than 1500 ms", "a hung command");
    claude_free_answer(&answer);
    close_page(&page);
}

static void expect_look_again(const claude_answer *answer, const char *said, const char *label) {
    expect_failure(answer, said, label);
    check_text_or_none(json_text(answer->refusal, "fix"), CLAUDE_LOOK_AGAIN, label);
}

/** An asker whose change of a plugin runs until page has a `plugin-disable.go`. */
static claude_asker *open_running_change(asking_page *page, bell *bell, const char *label) {
    open_page(page, label);
    page->place.changed = ring;
    page->place.context = bell;
    answer_as_recorded(page, "plugin-disable.out", "plugin-disable.txt");
    write_text(page->folder, "plugin-disable.hang", "");
    claude_asker *asker = claude_open_asker(&page->place, &CLAUDE_PLUGIN_CHANGE);
    cJSON *words = plugin_change_words(PLUGIN_SWITCH_OFF, "plum@orchard", NULL, NULL);
    CHECK(claude_ask(asker, words));
    cJSON_Delete(words);
    wait_for(page, "plugin-disable.started");
    return asker;
}

static void a_change_ends_beside_a_page_that_was_left(void) {
    asking_page page;
    bell bell = {SPISOR_MUTEX_INIT, 0};
    claude_asker *asker = open_running_change(&page, &bell, "left-change");
    claude_leave(asker);
    CHECK(!claude_ask(asker, NULL));
    CHECK(!claude_wait(asker, 100));
    write_text(page.folder, "plugin-disable.go", "");
    CHECK(claude_wait(asker, PATIENCE_MILLISECONDS));
    claude_answer answer = settled(asker);
    expect_answered(&answer, "a change beside a page that was left");
    CHECK(cJSON_IsTrue(member(answer.value, "isDone")));
    claude_free_answer(&answer);
    claude_stop(asker);
    CHECK(times_rung(&bell) == 1);
    answer = settled(asker);
    expect_answered(&answer, "a change");
    claude_free_answer(&answer);
    claude_close_asker(asker);
    close_page(&page);
}

static void a_change_cut_short_says_to_look_again(void) {
    asking_page page;
    bell bell = {SPISOR_MUTEX_INIT, 0};
    claude_asker *asker = open_running_change(&page, &bell, "stopped-change");
    claude_stop(asker);
    CHECK(claude_wait(asker, 0));
    claude_answer answer = settled(asker);
    expect_look_again(&answer, "stopped", "a change that was stopped");
    CHECK(times_rung(&bell) == 1);
    claude_free_answer(&answer);
    claude_close_asker(asker);
    write_text(page.folder, "version.hang", "");
    answer = answer_to(&page, &IMPATIENT_CHANGE, NULL);
    expect_look_again(&answer, "took longer than 1500 ms", "a change that took too long");
    claude_free_answer(&answer);
    close_page(&page);
}

static void a_change_leaves_nothing_for_the_next(void) {
    asking_page page;
    bell bell = {SPISOR_MUTEX_INIT, 0};
    claude_asker *asker = open_running_change(&page, &bell, "next-change");
    write_text(page.folder, "plugin-disable.go", "");
    claude_answer answer = settled(asker);
    expect_answered(&answer, "a change");
    claude_free_answer(&answer);
    cJSON *words = plugin_change_words(PLUGIN_ADD, "pear@orchard", NULL, NULL);
    CHECK(claude_ask(asker, words));
    CHECK(claude_look(asker, &answer));
    CHECK(answer.earlier == NULL && answer.earlier_at == 0);
    claude_free_answer(&answer);
    answer = settled(asker);
    CHECK(answer.state == CLAUDE_FAILED && answer.earlier == NULL && answer.earlier_at == 0);
    claude_free_answer(&answer);
    cJSON_Delete(words);
    claude_close_asker(asker);
    close_page(&page);
}

static void a_program_that_is_not_there_is_a_failure(void) {
    asking_page page;
    open_page(&page, "missing");
    char *nowhere = below(page.folder, "nowhere.exe");
    page.place.binary = nowhere;
    claude_answer answer = answer_to(&page, &CLAUDE_VERSION_QUESTION, NULL);
    expect_failure(&answer, "nowhere", "no program");
    claude_free_answer(&answer);
    spisor_memory_release(nowhere);
    close_page(&page);
}

static void a_version_is_read_and_compared(void) {
    CHECK(claude_is_supported("2.1.325") && claude_is_supported("2.1.1000") && claude_is_supported("2.2.0"));
    CHECK(claude_is_supported("3.0.0") && claude_is_supported("2.1.358-beta.1"));
    CHECK(!claude_is_supported("2.1.324") && !claude_is_supported("2.0.999") && !claude_is_supported("1.9.999"));
    CHECK(!claude_is_supported("") && !claude_is_supported("2.1") && !claude_is_supported("newest"));

    asking_page page;
    open_page(&page, "version");
    write_text(page.folder, "version.out", "2.1.99 (Claude Code)\r\n");
    claude_answer answer = answer_to(&page, &CLAUDE_VERSION_QUESTION, NULL);
    expect_json(answer.value, "{\"version\":\"2.1.99\",\"isSupported\":false}", "an old one");
    claude_free_answer(&answer);
    write_text(page.folder, "version.out", "clang 21\n");
    answer = answer_to(&page, &CLAUDE_VERSION_QUESTION, NULL);
    expect_failure(&answer, "did not answer with a version", "another program called claude");
    claude_free_answer(&answer);
    close_page(&page);
}

int main(void) {
    an_answer_comes_with_its_time();
    a_failure_shows_no_earlier_value_as_new();
    one_question_is_asked_once_at_a_time();
    a_hung_command_is_left_and_asked_anew();
    a_command_that_takes_too_long_is_a_failure();
    a_change_ends_beside_a_page_that_was_left();
    a_change_cut_short_says_to_look_again();
    a_change_leaves_nothing_for_the_next();
    a_program_that_is_not_there_is_a_failure();
    a_version_is_read_and_compared();
    return check_summary("ask_test");
}
