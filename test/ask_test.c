#include "asking.h"
#include "plugins.h"
#include "version.h"

/** @file What Claude Code answers about its version, and that one change of a plugin leaves nothing for the next. */

static void wait_for(const asking_page *page, const char *name) {
    for (int waited = 0; waited < PATIENCE_MILLISECONDS && !has_file(page->folder, name); waited += 10) {
        wait_milliseconds(10);
    }
    CHECK(has_file(page->folder, name));
}

/** An asker whose change of a plugin runs until page has a `plugin-disable.go`. */
static spisor_program_asker *open_running_change(asking_page *page) {
    open_page(page, "next-change");
    answer_as_recorded(page, "plugin-disable.out", "plugin-disable.txt");
    write_text(page->folder, "plugin-disable.hang", "");
    spisor_program_asker *asker = spisor_program_open_asker(&page->place, &CLAUDE_PLUGIN_CHANGE);
    cJSON *words = plugin_change_words(PLUGIN_SWITCH_OFF, "plum@orchard", NULL, NULL);
    CHECK(spisor_program_ask(asker, words));
    cJSON_Delete(words);
    wait_for(page, "plugin-disable.started");
    return asker;
}

static void a_change_leaves_nothing_for_the_next(void) {
    asking_page page;
    spisor_program_asker *asker = open_running_change(&page);
    write_text(page.folder, "plugin-disable.go", "");
    spisor_program_answer answer = settled(asker);
    expect_answered(&answer, "a change");
    spisor_program_free_answer(&answer);
    cJSON *words = plugin_change_words(PLUGIN_ADD, "pear@orchard", NULL, NULL);
    CHECK(spisor_program_ask(asker, words));
    CHECK(spisor_program_look_at_answer(asker, &answer));
    CHECK(answer.earlier == NULL && answer.earlier_at == 0);
    spisor_program_free_answer(&answer);
    answer = settled(asker);
    CHECK(answer.state == SPISOR_PROGRAM_ASKING_FAILED && answer.earlier == NULL && answer.earlier_at == 0);
    spisor_program_free_answer(&answer);
    cJSON_Delete(words);
    spisor_program_close_asker(asker);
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
    spisor_program_answer answer = answer_to(&page, &CLAUDE_VERSION_QUESTION, NULL);
    expect_json(answer.value, "{\"version\":\"2.1.99\",\"isSupported\":false}", "an old one");
    spisor_program_free_answer(&answer);
    write_text(page.folder, "version.out", "clang 21\n");
    answer = answer_to(&page, &CLAUDE_VERSION_QUESTION, NULL);
    expect_failure(&answer, "did not answer with a version", "another program called claude");
    spisor_program_free_answer(&answer);
    close_page(&page);
}

int main(void) {
    a_change_leaves_nothing_for_the_next();
    a_version_is_read_and_compared();
    return check_summary("ask_test");
}
