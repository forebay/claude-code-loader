#if !defined(_WIN32)
#define _XOPEN_SOURCE 700
#endif

#define MODEL_SCENE_FOLDER "pages-terminal"
#include "file_times.h"
#include "pages_scene.h"

#include "library_symbol.h"
#include "pseudo_terminal.h"

/**
 * @file
 * `cc`'s pages as a user sees them: this test starts itself as a program in a terminal of its own, 80 and 50 columns wide,
 * over the library that answers `terminal.pages.0`, and types into it. Each screen it waited for is left in the test's
 * folder as text.
 */

#define PROGRAM_MODE "program"
#define ENTER "\r"
#define ESCAPE "\x1b"
#define UP "\x1b[A"
#define DOWN "\x1b[B"
#define NO_PROGRAM 11

/** What a program is started to show. */
typedef struct shown_scene {
    const char *name;
    const char *page;
    const char *stored;
    int has_login;
    int has_providers;
    const char *settings;
    /** What `claude --version` says, NULL where there is no Claude Code. */
    const char *version;
    /** What `claude agents` and `claude plugin list` say, NULL for none. */
    const char *agents;
    const char *plugins;
} shown_scene;

#define TODAY "2.1.358 (Claude Code)\n"

#define CHOSEN MAP("\"opus\": [" ONE ", " LOGIN "], \"sonnet\": [" LOGIN "], \"haiku\": [" GRAIN ", " LOGIN "]")

#define OPUS_AND_PLAN "{\"model\": \"opus\", \"permissions\": {\"defaultMode\": \"plan\"}}"

#define OPUS_ALONE MAP("\"opus\": [" ONE ", " LOGIN "]")

/** The scene in whose project settings of its own say otherwise. */
#define OVERRULED "settings-overruled"
#define PROJECTS_SETTINGS "{\"model\": \"haiku\", \"env\": {\"HTTPS_PROXY\": \"http://proxy.example\"}}"

/** The scene in whose folder a helper gives Claude Code a key. */
#define HELPED "home-helper"

/** The scenes with limits that were told, with some whose time is over or whose form is strange, and with a broken record. */
#define LIMITS "limits"
#define LIMITS_OVER "limits-over"
#define LIMITS_UNREAD "limits-unreadable"

/** The scene in which Claude Code asks another service. */
#define REFUSED "home-refused"

static const shown_scene SCENES[] = {
    {"home", HOME_PAGE, CHOSEN, 1, 1, OPUS_AND_PLAN, TODAY, THREE_OPEN, SOME_PLUGINS},
    {"sessions", SESSIONS_PAGE, CHOSEN, 1, 1, "{}", TODAY, THREE_OPEN, SOME_PLUGINS},
    {"home-new", HOME_PAGE, NULL, 0, 0, "{}", TODAY, NULL, NULL},
    {REFUSED, HOME_PAGE, CHOSEN, 1, 1, "{\"env\": {\"CLAUDE_CODE_USE_BEDROCK\": \"1\"}}", TODAY, NULL, NULL},
    {HELPED, HOME_PAGE, CHOSEN, 0, 1, "{}", TODAY, NULL, NULL},
    {"models", MODELS_PAGE, CHOSEN, 1, 1, "{}", TODAY, NULL, NULL},
    {"missing", HOME_PAGE, NULL, 0, 1, "{}", NULL, NULL, NULL},
    {"too-old", HOME_PAGE, CHOSEN, 1, 1, "{}", "2.1.310 (Claude Code)\n", NULL, NULL},
    {"servers", SERVERS_PAGE, CHOSEN, 1, 1, "{}", TODAY, NULL, NULL},
    {"auto-mode", AUTO_MODE_PAGE, OPUS_ALONE, 1, 1, "{}", TODAY, NULL, NULL},
    {"settings", SETTINGS_PAGE, CHOSEN, 1, 1, OPUS_AND_PLAN, TODAY, NULL, NULL},
    {OVERRULED, SETTINGS_PAGE, CHOSEN, 0, 1, OPUS_AND_PLAN, TODAY, NULL, NULL},
    {"settings-unreadable", SETTINGS_PAGE, CHOSEN, 1, 1, "{ no json", TODAY, NULL, NULL},
    {"home-unreadable", HOME_PAGE, CHOSEN, 1, 1, "{ no json", TODAY, NULL, NULL},
    {"auto-mode-named", AUTO_MODE_PAGE, OPUS_ALONE, 1, 1, "{\"env\": {\"CLAUDE_CODE_AUTO_MODE_MODEL\": \"pear-9\"}}", TODAY, NULL, NULL},
    {LIMITS, HOME_PAGE, CHOSEN, 1, 1, "{}", TODAY, NULL, NULL},
    {LIMITS_OVER, LIMITS_PAGE, CHOSEN, 1, 1, "{}", TODAY, NULL, NULL},
    {LIMITS_UNREAD, LIMITS_PAGE, CHOSEN, 1, 1, "{}", TODAY, NULL, NULL},
    {"limits-none", LIMITS_PAGE, CHOSEN, 1, 1, "{}", TODAY, NULL, NULL},
    {"plugins", CLAUDE_PLUGINS_PAGE, CHOSEN, 1, 1, "{}", TODAY, NULL, SOME_PLUGINS},
};

static const char *itself;

/* The program. */

static const shown_scene *scene_named(const char *name) {
    for (size_t index = 0; index < sizeof SCENES / sizeof *SCENES; index++) {
        if (strcmp(SCENES[index].name, name) == 0) {
            return &SCENES[index];
        }
    }
    return NULL;
}

static const terminal_pages *drawing;
static terminal_opened *terminal_open;

static void leave_to_start(void *context, const cJSON *words, const char *folder) {
    scene_start(context, words, folder);
    CHECK(drawing->leave(drawing->context, terminal_open, 0) == SPISOR_OK);
}

static void record_earlier_sessions(void) {
    char text[1024];
    double now = (double)now_milliseconds();
    snprintf(text, sizeof text,
             "[{\"id\": \"quince\", \"folder\": \"%s\", \"seenAt\": %.0f, \"model\": \"claude-opus-5-6\", \"title\": \"Plant the quince\"},"
             "{\"id\": \"4f1c9a77\", \"folder\": \"%s\", \"seenAt\": %.0f, \"model\": \"claude-sonnet-5-6\", \"title\": null},"
             "{\"id\": \"well\", \"folder\": \"%s\", \"seenAt\": %.0f, \"model\": null, \"title\": \"Mend the well\"}]",
             ORCHARD, now - 60000, MEADOW, now - 3 * 86400000.0, USER_FOLDER "/mill", now - 40 * 86400000.0);
    write_scene_file(RECORD, "sessions.json", text);
}

static const char *projects_settings(const char *name) {
    return strcmp(name, OVERRULED) == 0 ? PROJECTS_SETTINGS : strcmp(name, HELPED) == 0 ? "{\"apiKeyHelper\": \"no-such-helper\"}" : "{}";
}

static const char *login_said_in(const shown_scene *shown) {
    return strcmp(shown->name, HELPED) == 0    ? "{\"loggedIn\": true, \"authMethod\": \"api_key_helper\", \"loginExpiresAt\": null}"
           : strcmp(shown->name, REFUSED) == 0 ? "{\"loggedIn\": true, \"authMethod\": \"third_party\", \"apiProvider\": \"bedrock\"}"
           : shown->has_login                  ? SIGNED_IN
                                               : SIGNED_OUT;
}

static void keep_shown_limits(const char *name) {
    int64_t now = now_milliseconds() / 1000;
    int is_over = strcmp(name, LIMITS_OVER) == 0;
    char renewed[32];
    char model[160];
    snprintf(renewed, sizeof renewed, "%lld", (long long)(now + (is_over ? -7200 : 4 * 86400)));
    snprintf(model, sizeof model, "{\"others\": {\"a1b2\": {\"utilization\": 0.91, \"resets_at\": %s}}}", renewed);
    const forebay_pair headers[] = {{WEEK_HEADER "utilization", "0.62"}, {WEEK_HEADER "reset", renewed},
                                    {FIVE_HOURS_HEADER "utilization", is_over ? "much" : "0.3"}, {MODELS_HEADER, model}};
    if (is_over || strcmp(name, LIMITS) == 0) {
        keep_limits(headers, 4, (double)(now - (is_over ? 10800 : 60)) * 1000);
    } else if (strcmp(name, LIMITS_UNREAD) == 0) {
        write_scene_file(SETTINGS_FOLDER, "limits.json", "{ no json");
    }
}

static void prepare_scene(pages_scene *scene, const shown_scene *shown) {
    offer_everything();
    stand_in.provider_count = shown->has_providers ? 2 : 0;
    lay_out_scene(scene, shown->stored);
    keep_shown_limits(shown->name);
    if (shown->has_login) {
        sign_in(scene);
        record_session(20);
    }
    if (strcmp(shown->page, SESSIONS_PAGE) == 0) {
        record_earlier_sessions();
    }
    answer_claude("agents.out", shown->agents == NULL ? "[]\n" : shown->agents);
    if (shown->plugins != NULL) {
        answer_claude("plugin-list.out", shown->plugins);
    }
    if (shown->agents != NULL || strcmp(shown->page, SERVERS_PAGE) == 0) {
        add_servers();
    }
    answer_claude("mcp-list.out", CHECKED_SERVERS);
    answer_claude("plugin-install.out", "{\"outcome\": \"error\", \"shownCommand\": {\"pluginId\": \"cider@orchard-tools\", "
                                        "\"command\": \"npm install --global cider-press\", \"sha256\": \"5e1f\"}}\n");
    answer_claude("plugin-install.hang", "");
    stand_in.claude = shown->version == NULL ? NULL : FAKE_CLAUDE_PATH;
    answer_claude("version.out", shown->version == NULL ? "" : shown->version);
    answer_claude("auth-status.out", login_said_in(shown));
    write_scene_file(USER_FOLDER "/.claude", "settings.json", shown->settings);
    write_scene_file(ORCHARD "/.claude", "settings.json", projects_settings(shown->name));
    make_pages(scene);
    scene->place.start = leave_to_start;
}

/** Shows the scene and prints the words Claude Code was to be started with once the terminal is itself again. */
static int run_program(const char *name) {
    static pages_scene scene;
    cJSON *refusal = NULL;
    cJSON *declared = declare_defaults();
    const terminal_writer *writer = NULL;
    const shown_scene *shown = scene_named(name);
    terminal_options options = SPISOR_INIT(terminal_options);
    terminal_ending ending = SPISOR_INIT(terminal_ending);
    spisor_refusal why = SPISOR_INIT(spisor_refusal);
    drawing = table_of_library(TERMINAL_LIBRARY_PATH, "terminal_pages_table");
    prepare_scene(&scene, shown);
    options.name = "cc";
    options.page = shown->page;
    if (drawing->open(drawing->context, &options, claude_pages_program(scene.pages), &terminal_open, &writer, &why) != SPISOR_OK ||
        !claude_pages_open(scene.pages, writer, &refusal) ||
        drawing->run(drawing->context, terminal_open, &ending, &why) != SPISOR_OK) {
        fprintf(stderr, "%s\n", why.detail == NULL ? "the pages did not open" : why.detail);
        return NO_PROGRAM;
    }
    char *words = scene.started == NULL ? NULL : cJSON_PrintUnformatted(scene.started);
    clear_scene(&scene);
    drawing->close(drawing->context, terminal_open);
    printf("starts %s\n", words == NULL ? "nothing" : words);
    cJSON_free(words);
    cJSON_Delete(declared);
    return check_failures;
}

/* The user. */

static void keep_screen(pseudo_terminal *terminal, const char *name) {
    char file[128];
    runtime_pause_milliseconds(2 * TERMINAL_KEY_MILLISECONDS);
    terminal_look(terminal);
    snprintf(file, sizeof file, "%s-%d.txt", name, terminal->screen.columns);
    write_scene_file(WHOLE_SCENE "/screens", file, screen_text(&terminal->screen));
}

static void finish_with(pseudo_terminal *terminal, const char *said) {
    CHECK(terminal_finish(terminal) == 0);
    if (strstr(terminal->written, said) == NULL) {
        fprintf(stderr, "the program did not say `%s`\n", said);
        check_failures++;
    }
    spisor_memory_release(terminal->written);
}

static void home_leads_to_the_models_and_back_and_starts(int columns) {
    pseudo_terminal terminal;
    terminal_start(&terminal, columns, itself, PROGRAM_MODE, "home");
    terminal_wait_for(&terminal, "Jan 14");
    terminal_wait_for(&terminal, "2 open");
    terminal_wait_for(&terminal, "4 on");
    CHECK(terminal_shows(&terminal, "Start") && terminal_shows(&terminal, "Continue") && terminal_shows(&terminal, "Stone One"));
    keep_screen(&terminal, "home");
    terminal_press(&terminal, "m");
    terminal_wait_for(&terminal, "1 Stone One");
    terminal_press(&terminal, ESCAPE);
    terminal_wait_for(&terminal, "Continue");
    terminal_press(&terminal, DOWN);
    terminal_press(&terminal, ENTER);
    finish_with(&terminal, "starts [\"--continue\"]");
}

static void a_model_is_asked_for_before_it_is_taken_out(int columns) {
    pseudo_terminal terminal;
    terminal_start(&terminal, columns, itself, PROGRAM_MODE, "models");
    terminal_wait_for(&terminal, "not there");
    keep_screen(&terminal, "models");
    terminal_press(&terminal, "d");
    terminal_wait_for(&terminal, "No, leave it");
    keep_screen(&terminal, "models-take-out");
    terminal_press(&terminal, ENTER);
    terminal_wait_for(&terminal, "1 Stone One");
    terminal_press(&terminal, ESCAPE);
    finish_with(&terminal, "starts nothing");
}

static void the_sessions_are_shown_and_a_waiting_one_is_pointed_at(int columns) {
    pseudo_terminal terminal;
    terminal_start(&terminal, columns, itself, PROGRAM_MODE, "sessions");
    terminal_wait_for(&terminal, "Paint the fence");
    for (int row = 0; row < 3; row++) {
        terminal_press(&terminal, UP);
    }
    CHECK(terminal_shows(&terminal, "Mend the well") && terminal_shows(&terminal, "no title, 4f1c9a"));
    keep_screen(&terminal, "sessions");
    terminal_press(&terminal, ENTER);
    terminal_wait_for(&terminal, "cannot be brought");
    terminal_press(&terminal, ESCAPE);
    finish_with(&terminal, "starts nothing");
}

static void expect_nothing_agreed_to(void) {
    char *calls = read_scene_file(CLAUDE_ANSWERS, "calls");
    CHECK(calls != NULL && strstr(calls, "plugin install") != NULL && strstr(calls, "--accept-command") == NULL);
    spisor_memory_release(calls);
}

static void plugins_are_shown_searched_and_added(int columns) {
    pseudo_terminal terminal;
    remove_scene_file(CLAUDE_ANSWERS, "plugin-install.go");
    terminal_start(&terminal, columns, itself, PROGRAM_MODE, "plugins");
    terminal_wait_for(&terminal, "grafting");
    terminal_press(&terminal, DOWN);
    terminal_wait_for(&terminal, "graft-check");
    keep_screen(&terminal, "plugins");
    terminal_press(&terminal, ENTER);
    terminal_wait_for(&terminal, "From the marketplace");
    keep_screen(&terminal, "plugins-one");
    terminal_press(&terminal, ESCAPE);
    terminal_wait_for(&terminal, "beekeeping");
    terminal_press(&terminal, "/");
    terminal_press(&terminal, "cid");
    terminal_press(&terminal, ENTER);
    terminal_press(&terminal, "a");
    terminal_wait_for(&terminal, "adding...");
    terminal_press(&terminal, ESCAPE);
    terminal_wait_for(&terminal, "compost");
    answer_claude("plugin-install.go", "");
    terminal_wait_for(&terminal, "wants to run a command");
    keep_screen(&terminal, "plugins-wants");
    terminal_press(&terminal, DOWN);
    terminal_press(&terminal, ENTER);
    terminal_wait_for(&terminal, "Turns the heap");
    terminal_wait_for(&terminal, "On offer.");
    expect_nothing_agreed_to();
    terminal_press(&terminal, ESCAPE);
    terminal_wait_for(&terminal, "beekeeping");
    terminal_press(&terminal, UP);
    terminal_press(&terminal, ENTER);
    terminal_wait_for(&terminal, "Yes, run it");
    keep_screen(&terminal, "plugins-run");
    terminal_press(&terminal, ENTER);
    terminal_wait_for(&terminal, "Nothing was run");
    expect_nothing_agreed_to();
    terminal_press(&terminal, ESCAPE);
    finish_with(&terminal, "starts nothing");
}

static void servers_are_shown_and_checked(int columns) {
    pseudo_terminal terminal;
    terminal_start(&terminal, columns, itself, PROGRAM_MODE, "servers");
    terminal_wait_for(&terminal, "seeds");
    keep_screen(&terminal, "servers");
    terminal_press(&terminal, "c");
    terminal_wait_for(&terminal, "Yes, check them");
    keep_screen(&terminal, "servers-check");
    terminal_press(&terminal, DOWN);
    terminal_press(&terminal, ENTER);
    terminal_wait_for(&terminal, "Calendar");
    terminal_press(&terminal, DOWN);
    terminal_press(&terminal, DOWN);
    terminal_wait_for(&terminal, "It ended before it");
    keep_screen(&terminal, "servers-checked");
    terminal_press(&terminal, ENTER);
    terminal_wait_for(&terminal, "Added by you");
    keep_screen(&terminal, "servers-one");
    terminal_press(&terminal, ESCAPE);
    terminal_press(&terminal, ESCAPE);
    finish_with(&terminal, "starts nothing");
}

static void auto_mode_is_shown_and_sonnet_given_to_the_login(int columns) {
    pseudo_terminal terminal;
    terminal_start(&terminal, columns, itself, PROGRAM_MODE, "auto-mode");
    terminal_wait_for(&terminal, "Git Destructive");
    keep_screen(&terminal, "auto-mode");
    for (int row = 0; row < 3; row++) {
        terminal_press(&terminal, DOWN);
    }
    terminal_press(&terminal, ENTER);
    terminal_wait_for(&terminal, "A force-push");
    keep_screen(&terminal, "auto-mode-rule");
    terminal_press(&terminal, ESCAPE);
    for (int row = 0; row < 3; row++) {
        terminal_press(&terminal, UP);
    }
    terminal_press(&terminal, ENTER);
    terminal_wait_for(&terminal, "Yes, give it");
    keep_screen(&terminal, "auto-mode-give");
    terminal_press(&terminal, DOWN);
    terminal_press(&terminal, ENTER);
    terminal_wait_for(&terminal, "your Claude login");
    terminal_wait_for(&terminal, "Git Destructive");
    CHECK(!terminal_shows(&terminal, "Give Sonnet"));
    terminal_press(&terminal, ESCAPE);
    finish_with(&terminal, "starts nothing");
}

static void settings_are_shown_and_chosen(int columns) {
    pseudo_terminal terminal;
    terminal_start(&terminal, columns, itself, PROGRAM_MODE, "settings");
    terminal_wait_for(&terminal, "They stand in");
    keep_screen(&terminal, "settings");
    terminal_press(&terminal, DOWN);
    terminal_press(&terminal, ENTER);
    terminal_wait_for(&terminal, "Accept edits");
    keep_screen(&terminal, "settings-mode");
    for (int row = 0; row < 3; row++) {
        terminal_press(&terminal, DOWN);
    }
    terminal_press(&terminal, ENTER);
    terminal_wait_for(&terminal, "Yes, ask for nothing");
    keep_screen(&terminal, "settings-bypass");
    terminal_press(&terminal, DOWN);
    terminal_press(&terminal, ENTER);
    terminal_wait_for(&terminal, "They stand in");
    CHECK(terminal_shows(&terminal, "Bypass permissions"));
    terminal_press(&terminal, ESCAPE);
    finish_with(&terminal, "starts nothing");
}

static void settings_that_do_not_hold_are_shown(int columns) {
    pseudo_terminal terminal;
    terminal_start(&terminal, columns, itself, PROGRAM_MODE, OVERRULED);
    terminal_wait_for(&terminal, "HTTPS_PROXY");
    keep_screen(&terminal, OVERRULED);
    terminal_press(&terminal, DOWN);
    terminal_press(&terminal, DOWN);
    keep_screen(&terminal, "settings-uncounted");
    terminal_press(&terminal, ESCAPE);
    finish_with(&terminal, "starts nothing");
    terminal_start(&terminal, columns, itself, PROGRAM_MODE, "settings-unreadable");
    terminal_wait_for(&terminal, "Read it again");
    keep_screen(&terminal, "settings-unreadable");
    terminal_press(&terminal, ESCAPE);
    finish_with(&terminal, "starts nothing");
}

static void a_first_start_and_a_refused_one_are_told(int columns) {
    static const struct {
        const char *name;
        const char *said;
    } CASES[] = {{"home-new", "Sign in to Claude"}, {REFUSED, "Amazon Bedrock"}, {HELPED, "a key from a helper"}};
    for (size_t index = 0; index < sizeof CASES / sizeof *CASES; index++) {
        pseudo_terminal terminal;
        terminal_start(&terminal, columns, itself, PROGRAM_MODE, CASES[index].name);
        terminal_wait_for(&terminal, CASES[index].said);
        keep_screen(&terminal, CASES[index].name);
        terminal_press(&terminal, ESCAPE);
        finish_with(&terminal, "starts nothing");
    }
}

static void claude_is_offered_where_it_is_missing_or_too_old(int columns) {
    static const char *const NAMES[] = {"missing", "too-old"};
    static const char *const ROWS[] = {"Install Claude Code", "Update Claude Code"};
    static const char *const TITLES[] = {"Install Claude Code?", "Update Claude Code?"};
    for (size_t index = 0; index < 2; index++) {
        char home[64];
        pseudo_terminal terminal;
        terminal_start(&terminal, columns, itself, PROGRAM_MODE, NAMES[index]);
        terminal_wait_for(&terminal, ROWS[index]);
        CHECK(!terminal_shows(&terminal, TITLES[index]));
        snprintf(home, sizeof home, "home-%s", NAMES[index]);
        keep_screen(&terminal, home);
        for (size_t row = 0; row < index; row++) {
            terminal_press(&terminal, UP);
        }
        terminal_press(&terminal, ENTER);
        terminal_wait_for(&terminal, TITLES[index]);
        keep_screen(&terminal, NAMES[index]);
        terminal_press(&terminal, ENTER);
        terminal_wait_for(&terminal, "Continue");
        terminal_press(&terminal, ESCAPE);
        finish_with(&terminal, "starts nothing");
    }
}

static void what_is_not_known_is_shown_as_that(int columns) {
    static const char *const SHOWN[][2] = {{"home-unreadable", "cannot be read"}, {"auto-mode-named", "pear-9"}};
    for (size_t index = 0; index < sizeof SHOWN / sizeof *SHOWN; index++) {
        pseudo_terminal terminal;
        terminal_start(&terminal, columns, itself, PROGRAM_MODE, SHOWN[index][0]);
        terminal_wait_for(&terminal, SHOWN[index][1]);
        keep_screen(&terminal, SHOWN[index][0]);
        terminal_press(&terminal, ESCAPE);
        finish_with(&terminal, "starts nothing");
    }
}

static void the_limits_are_shown_as_they_were_told(int columns) {
    static const char *const SHOWN[][2] = {{LIMITS_OVER, "no number came"}, {LIMITS_UNREAD, "are damaged"}, {"limits-none", "No number yet"}};
    pseudo_terminal terminal;
    terminal_start(&terminal, columns, itself, PROGRAM_MODE, LIMITS);
    terminal_wait_for(&terminal, "62%");
    keep_screen(&terminal, "home-limits");
    terminal_press(&terminal, "l");
    terminal_wait_for(&terminal, "91%");
    CHECK(terminal_shows(&terminal, "30%") && terminal_shows(&terminal, "5 hours") && terminal_shows(&terminal, "/usage"));
    keep_screen(&terminal, LIMITS);
    terminal_press(&terminal, ESCAPE);
    terminal_wait_for(&terminal, "Continue");
    terminal_press(&terminal, ESCAPE);
    finish_with(&terminal, "starts nothing");
    for (size_t index = 0; index < sizeof SHOWN / sizeof *SHOWN; index++) {
        terminal_start(&terminal, columns, itself, PROGRAM_MODE, SHOWN[index][0]);
        terminal_wait_for(&terminal, SHOWN[index][1]);
        CHECK(!terminal_shows(&terminal, "%"));
        keep_screen(&terminal, SHOWN[index][0]);
        terminal_press(&terminal, ESCAPE);
        finish_with(&terminal, "starts nothing");
    }
}

int main(int count, char **arguments) {
    static const int WIDTHS[] = {80, 50};
    itself = arguments[0];
    if (count == 3 && strcmp(arguments[1], PROGRAM_MODE) == 0) {
        return run_program(arguments[2]);
    }
    for (size_t index = 0; index < 2; index++) {
        home_leads_to_the_models_and_back_and_starts(WIDTHS[index]);
        the_sessions_are_shown_and_a_waiting_one_is_pointed_at(WIDTHS[index]);
        plugins_are_shown_searched_and_added(WIDTHS[index]);
        servers_are_shown_and_checked(WIDTHS[index]);
        auto_mode_is_shown_and_sonnet_given_to_the_login(WIDTHS[index]);
        the_limits_are_shown_as_they_were_told(WIDTHS[index]);
        settings_are_shown_and_chosen(WIDTHS[index]);
        settings_that_do_not_hold_are_shown(WIDTHS[index]);
        what_is_not_known_is_shown_as_that(WIDTHS[index]);
        a_model_is_asked_for_before_it_is_taken_out(WIDTHS[index]);
        a_first_start_and_a_refused_one_are_told(WIDTHS[index]);
        claude_is_offered_where_it_is_missing_or_too_old(WIDTHS[index]);
    }
    return check_summary("pages_terminal_test");
}
