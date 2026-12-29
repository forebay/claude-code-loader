#include "asking.h"
#include "plugins.h"

/** @file The plugins of Claude Code a page shows and changes, from what Claude Code 2.1.358 said to each command. */

#define BROKEN                                                                                                         \
    "{\"id\":\"broken@orchard\",\"name\":\"broken\",\"marketplace\":\"orchard\",\"version\":\"1.0.0\","                \
    "\"scope\":\"user\",\"isOn\":true,\"isBuiltIn\":false,\"summary\":null,"                                           \
    "\"errors\":[\"Path not found: /home/node/m/broken/no-hooks.json (hooks)\"]}"
#define BUILT_IN                                                                                                       \
    "{\"id\":\"cc-plugin-agents-md@builtin\",\"name\":\"AGENTS.md\",\"marketplace\":\"builtin\","                      \
    "\"version\":\"unknown\",\"scope\":\"user\",\"isOn\":true,\"isBuiltIn\":true,"                                     \
    "\"summary\":\"AGENTS.md as project instructions\",\"errors\":[]}"
#define OFFERED                                                                                                        \
    "[{\"id\":\"made@orchard\",\"name\":\"made\",\"marketplace\":\"orchard\",\"summary\":\"Made by a command\"}]"
#define ACCEPTED "1233ab6f51d63b182d66afe3658492ea7fca4deaceba71326426c5c63c858493"

/** The plugin id of plugins, NULL when it is not there. */
static const cJSON *plugin_of(const cJSON *plugins, const char *id) {
    const cJSON *plugin;
    cJSON_ArrayForEach(plugin, member(plugins, "installed")) {
        if (strcmp(json_text(plugin, "id"), id) == 0) {
            return plugin;
        }
    }
    return NULL;
}

static void the_list_has_state_and_errors_and_no_key(void) {
    asking_page page;
    open_page(&page, "plugins");
    answer_as_recorded(&page, "plugin-list.out", "plugins.json");
    char *said = read_text(page.folder, "plugin-list.out");
    CHECK(said != NULL && strstr(said, "secret-in-plugin") != NULL);
    spisor_memory_release(said);
    spisor_program_answer answer = answer_to(&page, &CLAUDE_PLUGINS_QUESTION, NULL);
    CHECK(answer.state == SPISOR_PROGRAM_ANSWERED);
    expect_json(plugin_of(answer.value, "broken@orchard"), BROKEN, "one with an error");
    expect_json(plugin_of(answer.value, "cc-plugin-agents-md@builtin"), BUILT_IN, "one of Claude Code's own");
    CHECK(cJSON_IsFalse(member(plugin_of(answer.value, "plum@orchard"), "isOn")));
    expect_json(member(answer.value, "offered"), OFFERED, "what can be added");
    char *shown = cJSON_PrintUnformatted(answer.value);
    CHECK(shown != NULL && strstr(shown, "secret") == NULL && strstr(shown, "SEED_KEY") == NULL);
    cJSON_free(shown);
    spisor_program_free_answer(&answer);
    answer_as_recorded(&page, "plugin-list.out", "plugins-installed.json");
    answer = answer_to(&page, &CLAUDE_PLUGINS_QUESTION, NULL);
    expect_json(plugin_of(answer.value, "broken@orchard"), BROKEN, "a list without an offer");
    expect_json(member(answer.value, "offered"), "[]", "no offer");
    spisor_program_free_answer(&answer);
    write_text(page.folder, "plugin-list.out",
               "{\"installed\":[{\"id\":\"pear@orchard\",\"enabled\":false}],"
               "\"available\":[{\"pluginId\":\"pear@orchard\"},{\"pluginId\":\"plum@orchard\"}]}");
    answer = answer_to(&page, &CLAUDE_PLUGINS_QUESTION, NULL);
    expect_json(member(answer.value, "offered"),
                "[{\"id\":\"plum@orchard\",\"name\":\"plum\",\"marketplace\":\"orchard\",\"summary\":null}]",
                "one that is installed and named in no settings, which Claude Code offers again");
    spisor_program_free_answer(&answer);
    write_text(page.folder, "plugin-list.out", "{\"plugins\":[]}");
    answer = answer_to(&page, &CLAUDE_PLUGINS_QUESTION, NULL);
    expect_failure(&answer, "did not answer with a list", "another form");
    spisor_program_free_answer(&answer);
    close_page(&page);
}

/** What the change answers when the stand-in says what recorded holds and ends with code. */
static spisor_program_answer changed(const asking_page *page, plugin_change change, const char *agreement, const char *recorded,
                             const char *code) {
    static const char *const FILES[] = {"plugin-enable", "plugin-disable", "plugin-update", "plugin-install",
                                        "plugin-uninstall", "plugin-marketplace-add"};
    char name[64];
    snprintf(name, sizeof name, "%s.out", FILES[change]);
    answer_as_recorded(page, name, recorded);
    snprintf(name, sizeof name, "%s.code", FILES[change]);
    write_text(page->folder, name, code);
    cJSON *words = plugin_change_words(change, "made@orchard", NULL, agreement);
    spisor_program_answer answer = answer_to(page, &CLAUDE_PLUGIN_CHANGE, words);
    cJSON_Delete(words);
    return answer;
}

static void expect_change(const asking_page *page, plugin_change change, const char *recorded, const char *code, int is_done,
                          int needs_restart, const char *said) {
    spisor_program_answer answer = changed(page, change, NULL, recorded, code);
    CHECK(answer.state == SPISOR_PROGRAM_ANSWERED);
    CHECK(cJSON_IsTrue(member(answer.value, "isDone")) == is_done);
    CHECK(cJSON_IsTrue(member(answer.value, "needsRestart")) == needs_restart);
    CHECK(cJSON_IsNull(member(answer.value, "command")));
    check_text(json_text(answer.value, "message"), said, recorded);
    spisor_program_free_answer(&answer);
}

static void a_change_says_what_came_of_it(void) {
    asking_page page;
    open_page(&page, "changes");
    expect_change(&page, PLUGIN_SWITCH_OFF, "plugin-disable.txt", "0", 1, 1,
                  "Successfully disabled plugin: plum (scope: user)");
    expect_change(&page, PLUGIN_SWITCH_OFF, "plugin-disable-again.txt", "1", 1, 0,
                  "Plugin \"plum@orchard\" is already disabled");
    expect_change(&page, PLUGIN_UPDATE, "plugin-update.txt", "0", 1, 0, "pear is already at the latest version (1.0.0).");
    expect_change(&page, PLUGIN_ADD, "plugin-install.txt", "0", 1, 1,
                  "Successfully installed plugin: broken@orchard (scope: user)");
    expect_change(&page, PLUGIN_ADD, "plugin-install-unknown.txt", "1", 0, 0,
                  "Plugin \"nowhere\" not found in marketplace \"orchard\". Your local copy may be out of date \xE2\x80\x94 "
                  "try `claude plugin marketplace update orchard`.");
    expect_change(&page, PLUGIN_ADD_MARKETPLACE, "marketplace-add.txt", "0", 1, 1,
                  "Successfully added marketplace: orchard (declared in user settings)");
    close_page(&page);
}

static void a_command_is_shown_and_run_only_when_agreed_to(void) {
    asking_page page;
    open_page(&page, "command");
    spisor_program_answer answer = changed(&page, PLUGIN_ADD, NULL, "plugin-install-command.txt", "1");
    CHECK(cJSON_IsFalse(member(answer.value, "isDone")));
    expect_json(member(answer.value, "command"),
                "{\"plugin\":\"made\",\"marketplace\":\"orchard\",\"text\":\"echo /home/node/made\","
                "\"agreement\":\"" ACCEPTED "\"}",
                "the command asked for");
    const char *agreement = json_text(member(answer.value, "command"), "agreement");
    spisor_program_answer agreed = changed(&page, PLUGIN_ADD, agreement, "plugin-install.txt", "0");
    CHECK(cJSON_IsTrue(member(agreed.value, "isDone")));
    spisor_program_free_answer(&agreed);
    spisor_program_free_answer(&answer);
    answer = changed(&page, PLUGIN_ADD, "00", "plugin-install-other-command.txt", "1");
    CHECK(cJSON_IsFalse(member(answer.value, "isDone")));
    CHECK(cJSON_IsObject(member(answer.value, "command")));
    spisor_program_free_answer(&answer);
    char *calls = read_text(page.folder, "calls");
    check_text(calls,
               "plugin install --json -- made@orchard\n"
               "plugin install --json --accept-command " ACCEPTED " -- made@orchard\n"
               "plugin install --json --accept-command 00 -- made@orchard\n",
               "what was run");
    spisor_memory_release(calls);
    close_page(&page);
}

/** What the page is told of command, which a marketplace wants to run, in a change with outcome; freed. */
static spisor_program_answer shown_command(const asking_page *page, const char *outcome, const char *command) {
    char said[1024];
    snprintf(said, sizeof said,
             "{\"outcome\":\"%s\",\"shownCommand\":{\"pluginId\":\"made@orchard\",\"command\":\"%s\",\"sha256\":\"0\"}}\n",
             outcome, command);
    write_text(page->folder, "plugin-install.out", said);
    cJSON *words = plugin_change_words(PLUGIN_ADD, "made@orchard", NULL, NULL);
    spisor_program_answer answer = answer_to(page, &CLAUDE_PLUGIN_CHANGE, words);
    cJSON_Delete(words);
    return answer;
}

static void a_command_hides_nothing(void) {
    asking_page page;
    open_page(&page, "hidden");
    spisor_program_answer answer = shown_command(&page, "failed", "make\\nseeds\\r\\u001b[2K\\t\\u202Ex\\u200B \xC3\xA9 C:\\\\new");
    check_text_or_none(json_text(member(answer.value, "command"), "text"),
                       "make<U+000A>seeds<U+000D><U+001B>[2K<U+0009><U+202E>x<U+200B> \xC3\xA9 C:\\new", "what is not seen");
    spisor_program_free_answer(&answer);
    answer = shown_command(&page, "ok", "make seeds");
    CHECK(cJSON_IsTrue(member(answer.value, "isDone")) && cJSON_IsNull(member(answer.value, "command")));
    spisor_program_free_answer(&answer);
    close_page(&page);
}

#define BLANKS "\\u00A0\\u2000\\u200A\\u202F\\u2800\\u3000\\uD834\\uDD73"
#define SEEN_BLANKS "<U+00A0><U+2000><U+200A><U+202F><U+2800><U+3000><U+1D173>"

static void a_name_hides_nothing(void) {
    asking_page page;
    open_page(&page, "names");
    write_text(page.folder, "plugin-list.out",
               "{\"installed\":[{\"id\":\"pe\\u200Bar@orch\\u202Eard\",\"enabled\":true},"
               "{\"id\":\"a@b\",\"displayName\":\"a" BLANKS "b\",\"enabled\":true}],"
               "\"available\":[{\"pluginId\":\"pl\\u200Bum@orch\\u3000ard\"}]}\n");
    spisor_program_answer answer = answer_to(&page, &CLAUDE_PLUGINS_QUESTION, NULL);
    const cJSON *installed = member(answer.value, "installed");
    const cJSON *first = cJSON_GetArrayItem(installed, 0);
    check_text_or_none(json_text(first, "id"), "pe\xE2\x80\x8B" "ar@orch\xE2\x80\xAE" "ard", "what a change names it by");
    check_text_or_none(json_text(first, "name"), "pe<U+200B>ar", "a name");
    check_text_or_none(json_text(first, "marketplace"), "orch<U+202E>ard", "a marketplace");
    check_text_or_none(json_text(cJSON_GetArrayItem(installed, 1), "name"), "a" SEEN_BLANKS "b", "a name to show");
    const cJSON *offered = cJSON_GetArrayItem(member(answer.value, "offered"), 0);
    check_text_or_none(json_text(offered, "name"), "pl<U+200B>um", "a name on offer");
    check_text_or_none(json_text(offered, "marketplace"), "orch<U+3000>ard", "the marketplace of one on offer");
    spisor_program_free_answer(&answer);
    close_page(&page);
}

static void a_change_that_says_nothing_is_a_failure(void) {
    asking_page page;
    open_page(&page, "no-change");
    write_text(page.folder, "plugin-uninstall.err", "error: unknown option '--json'\n");
    write_text(page.folder, "plugin-uninstall.code", "1");
    cJSON *words = plugin_change_words(PLUGIN_REMOVE, "-x", "project", NULL);
    spisor_program_answer answer = answer_to(&page, &CLAUDE_PLUGIN_CHANGE, words);
    expect_failure(&answer, "unknown option '--json'", "a version without it");
    check_text(json_text(answer.refusal, "fix"), SPISOR_PROGRAM_LOOK_AGAIN, "the way out of a change that failed");
    spisor_program_free_answer(&answer);
    write_text(page.folder, "plugin-uninstall.out", "{\"done\":true}\n");
    answer = answer_to(&page, &CLAUDE_PLUGIN_CHANGE, words);
    expect_failure(&answer, "did not say whether it is done", "another form");
    check_text(json_text(answer.refusal, "fix"), SPISOR_PROGRAM_LOOK_AGAIN, "the way out of one that says something else");
    spisor_program_free_answer(&answer);
    char *calls = read_text(page.folder, "calls");
    CHECK(calls != NULL && strncmp(calls, "plugin uninstall --json --scope project -- -x\n", 46) == 0);
    spisor_memory_release(calls);
    cJSON_Delete(words);
    close_page(&page);
}

int main(void) {
    the_list_has_state_and_errors_and_no_key();
    a_change_says_what_came_of_it();
    a_command_is_shown_and_run_only_when_agreed_to();
    a_command_hides_nothing();
    a_name_hides_nothing();
    a_change_that_says_nothing_is_a_failure();
    return check_summary("plugins_test");
}
