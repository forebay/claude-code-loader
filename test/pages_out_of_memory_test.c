#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#define MODEL_SCENE_FOLDER "pages-memory"
#include "pages_scene.h"

#include "allocation_failure.h"
#include "page_book.h"
#include "pages/own.h"
#include "pages/plugin_work.h"
#include "spisor/allocation.h"
#include "spisor/json_allocation.h"

/**
 * @file
 * Memory running out at each allocation of a page that is told and of a key pressed on it: the terminal hears of it, or the
 * page is as it would have been, or it says so itself; what the user chose is as it was or as it was meant to be; and
 * nothing is kept once the pages are closed.
 */

#define MOST_FAILURES 5
#define STORED MAP("\"opus\": [" ONE ", " LOGIN "], \"haiku\": [" GRAIN ", " LOGIN "]")
#define NO_KEY NULL
/** Each allocation fails in turn up to the first, then one in so many: a change writes files, and thousands take minutes. */
#define EACH_UP_TO 400
#define STRIDE 37
#define USERS_SETTINGS "{\"model\": \"opus\", \"permissions\": {\"defaultMode\": \"plan\"}}"
#define PROJECTS_SETTINGS "{\"model\": \"haiku\", \"env\": {\"CLAUDE_CODE_LOADER_TOLD\": \"1\"}}"
#define NAMING_SETTINGS "{\"env\": {\"CLAUDE_CODE_AUTO_MODE_MODEL\": \"pear-9\"}}"
#define HELPER_SETTINGS "{\"apiKeyHelper\": \"no-such-helper\"}"
/** What a project sets that Claude Code, asked in it, says to have another provider. */
#define ELSEWHERE_SETTINGS "{\"theirs\": true}"
#define TOKEN_SETTINGS "{\"env\": {\"ANTHROPIC_AUTH_TOKEN\": \"an-invented-token\"}}"
/** Of the last subject, for which the record is damaged. */
#define DAMAGED_LIMITS "{\"damaged\": true}"
#define NO_MEMORY_SAID "status Memory ran out. Close something else, then try again.\n"

/** A page, and a key pressed on one of its rows, NULL for the page to be told alone. */
typedef struct subject {
    const char *label;
    const char *page;
    const char *row;
    const char *key;
    /** What the page may say in place of the change, with nothing changed. */
    const char *otherwise;
    /** Whether the files are read for it too. */
    int is_first;
    /** What stands in the project's settings. */
    const char *projects;
} subject;

typedef struct outcome {
    spisor_status status;
    int has_failed;
    char sheet[BOOK_SHEET_SIZE];
    char *stored;
} outcome;

static pages_scene scene_now;
static page_book book;

static spisor_status keep_nothing(void *context, const char *text) {
    (void)context, (void)text;
    return SPISOR_OK;
}

static spisor_status keep_no_key(void *context, const char *key, const char *label) {
    (void)context, (void)key, (void)label;
    return SPISOR_OK;
}

/** @implNote A text there was no memory for is empty, an id too, which the terminal refuses and the page ends with then. */
static spisor_status take_row(void *context, const terminal_row *row) {
    const char *texts[8] = {row->label};
    size_t count = 1;
    for (size_t index = 0; index < row->cell_count; index++) {
        texts[count++] = row->cells[index].text;
    }
    texts[count++] = row->about;
    book_line(context, "row", texts, count);
    return SPISOR_OK;
}

static spisor_status take_bar(void *context, const terminal_bar *bar) {
    book_line(context, bar->is_known ? "bar" : "bar without a share", (const char *const[]){bar->label, bar->detail}, 2);
    return SPISOR_OK;
}

static spisor_status go_where_named(void *context, const char *page) {
    return page[0] == '\0' ? SPISOR_MALFORMED : book_go(context, page);
}

static int is_text(const char *one, const char *other) {
    return one != NULL && other != NULL && strcmp(one, other) == 0;
}

/** What was chosen, and the settings of Claude Code behind it. */
static char *stored_choices(void) {
    size_t length = 0;
    char *choices = (char *)spisor_read_file_reporting(SETTINGS, &length, &(spisor_read_outcome){SPISOR_READ_FAILED});
    char *settings = read_scene_file(USER_FOLDER "/.claude", "settings.json");
    const char *parts[2] = {choices, settings};
    char *stored = spisor_joined_text(parts, 2);
    spisor_memory_release(choices);
    spisor_memory_release(settings);
    return stored;
}

/** Tells the page seen once, whatever it answers. */
static spisor_status tell_once(void) {
    book.sheet[0] = '\0';
    book.column_count = 0;
    return book.program->tell(book.program->context, book_page(&book));
}

static spisor_status run_subject(const subject *asked) {
    if (asked->key == NO_KEY) {
        return tell_once();
    }
    return book.program->chosen(book.program->context, book_page(&book), asked->row, asked->key);
}

/** Opens the pages, with everything answered that page asks Claude Code. */
static void open_pages(const char *page) {
    cJSON *refusal = NULL;
    book_start(&book);
    book.writer.stand = keep_nothing;
    book.writer.key = keep_no_key;
    book.writer.row = take_row;
    book.writer.bar = take_bar;
    book.writer.go = go_where_named;
    make_pages(&scene_now);
    book.program = claude_pages_program(scene_now.pages);
    CHECK(claude_pages_open(scene_now.pages, &book.writer, &refusal));
    CHECK(refusal == NULL);
    book_open_page(&book, page);
    do {
        CHECK(tell_once() == SPISOR_OK);
        runtime_pause_milliseconds(20);
    } while (strstr(book.sheet, "asking") != NULL);
}

static void close_pages(void) {
    claude_pages_close(scene_now.pages, 0);
    scene_now.pages = NULL;
}

/** Leaves every page, and has the one of asked seen with what was chosen as it was laid out, and read unless that is asked. */
static void begin_anew(const subject *asked) {
    char *stored = stored_choices();
    book_end(&book);
    book.left[0] = '\0';
    cJSON_Delete(scene_now.started);
    scene_now.started = NULL;
    if (!is_text(stored, STORED USERS_SETTINGS)) {
        set_settings(STORED);
        write_scene_file(USER_FOLDER "/.claude", "settings.json", USERS_SETTINGS);
        pages_read_again(scene_now.pages);
    }
    spisor_memory_release(stored);
    book_open_page(&book, asked->page);
    if (asked->is_first) {
        pages_read_again(scene_now.pages);
    } else {
        CHECK(tell_once() == SPISOR_OK);
    }
}

/** Runs asked with the given allocation failing, 0 for none, and then has the page seen told with all the memory there is. */
static void run_with(const subject *asked, allocation_failure_mode mode, uint64_t attempt, outcome *came) {
    begin_anew(asked);
    fail_allocation(mode, attempt);
    came->status = run_subject(asked);
    came->has_failed = spisor_memory_failed();
    spisor_memory_fail_at(0);
    book_follow(&book);
    if (asked->key != NO_KEY) {
        CHECK(tell_once() == SPISOR_OK);
    }
    snprintf(came->sheet, sizeof came->sheet, "%s", book.sheet);
    CHECK(tell_once() == SPISOR_OK);
    came->stored = stored_choices();
}

static void report(const subject *asked, allocation_failure_mode mode, uint64_t attempt, const char *what) {
    fprintf(stderr, "%s, failing allocation %llu%s: %s\n", asked->label, (unsigned long long)attempt,
            allocation_failure_mode_name(mode), what);
    check_failures++;
}

/** Whether came is the page of what is stored now, which says beneath that memory ran out. */
static int is_said(const outcome *came, const outcome *before, const outcome *whole) {
    const char *now = is_text(came->stored, STORED USERS_SETTINGS) ? before->sheet : whole->sheet;
    size_t length = strlen(now);
    return strncmp(came->sheet, now, length) == 0 && strcmp(came->sheet + length, NO_MEMORY_SAID) == 0;
}

static int is_otherwise(const subject *asked, const outcome *came) {
    return asked->otherwise != NULL && strstr(came->sheet, asked->otherwise) != NULL && is_text(came->stored, STORED USERS_SETTINGS);
}

/** 0 once no allocation failed. */
static int run_failing(const subject *asked, const outcome *before, const outcome *whole, allocation_failure_mode mode,
                       uint64_t attempt) {
    static outcome came;
    run_with(asked, mode, attempt, &came);
    int is_heard = came.has_failed && came.status == SPISOR_OUT_OF_MEMORY;
    int is_whole = strcmp(came.sheet, whole->sheet) == 0 && is_text(came.stored, whole->stored);
    int is_told = came.has_failed && (is_said(&came, before, whole) || is_otherwise(asked, &came));
    if (!is_heard && (came.status != SPISOR_OK || (!is_whole && !is_told))) {
        report(asked, mode, attempt, "the page is another one and does not say why");
    }
    if (!is_text(came.stored, STORED USERS_SETTINGS) && !is_text(came.stored, whole->stored)) {
        report(asked, mode, attempt, "what was chosen is neither as before nor as meant");
    }
    spisor_memory_release(came.stored);
    return came.has_failed;
}

/** The page of asked before its key is pressed. */
static void look_before(const subject *asked, outcome *before) {
    begin_anew(asked);
    CHECK(tell_once() == SPISOR_OK);
    snprintf(before->sheet, sizeof before->sheet, "%s", book.sheet);
}

static const char *login_said_in(const char *projects) {
    return strcmp(projects, HELPER_SETTINGS) == 0      ? "{\"loggedIn\": true, \"authMethod\": \"api_key_helper\"}"
           : strcmp(projects, ELSEWHERE_SETTINGS) == 0 ? "{\"loggedIn\": true, \"authMethod\": \"third_party\", \"apiProvider\": \"pear\"}"
                                                       : SIGNED_IN;
}

static void keep_every_limit(void) {
    const forebay_pair headers[] = {{WEEK_HEADER "utilization", "0.62"}, {WEEK_HEADER "reset", "32503600000"},
                                    {FIVE_HOURS_HEADER "utilization", "much"},
                                    {MODELS_HEADER, "{\"others\": {\"a1b2\": {\"utilization\": 0.91, \"resets_at\": \"soon\"}}}"}};
    keep_limits(headers, 4, (double)now_milliseconds());
}

static void every_page_and_key_answers_whole_or_not(allocation_failure_mode mode) {
    static const subject SUBJECTS[] = {{"the files", HOME_PAGE, NULL, NO_KEY, NULL, 1, PROJECTS_SETTINGS},
                                       {"home", HOME_PAGE, NULL, NO_KEY, NULL, 0, PROJECTS_SETTINGS},
                                       {"install", APPLICATION_PAGE, NULL, NO_KEY, NULL, 0, PROJECTS_SETTINGS},
                                       {"limits", LIMITS_PAGE, NULL, NO_KEY, NULL, 0, PROJECTS_SETTINGS},
                                       {"the files for the limits", LIMITS_PAGE, NULL, NO_KEY, NULL, 1, PROJECTS_SETTINGS},
                                       {"models", MODELS_PAGE, NULL, NO_KEY, NULL, 0, PROJECTS_SETTINGS},
                                       {"start", HOME_PAGE, "start", "enter", NULL, 0, PROJECTS_SETTINGS},
                                       {"continue", HOME_PAGE, "continue", "enter", NULL, 0, PROJECTS_SETTINGS},
                                       {"sessions", SESSIONS_PAGE, NULL, NO_KEY, NULL, 0, PROJECTS_SETTINGS},
                                       {"take up", SESSIONS_PAGE, "earlier/quince", "enter", NULL, 0, PROJECTS_SETTINGS},
                                       {"plugins", CLAUDE_PLUGINS_PAGE, NULL, NO_KEY, NULL, 0, PROJECTS_SETTINGS},
                                       {"details of a plugin", CLAUDE_PLUGINS_PAGE, "installed/user/grafting@orchard-tools", "enter", NULL, 0, PROJECTS_SETTINGS},
                                       {"ask before removing", CLAUDE_PLUGINS_PAGE, "installed/user/weather@meadow", "d", NULL, 0, PROJECTS_SETTINGS},
                                       {"servers", SERVERS_PAGE, NULL, NO_KEY, NULL, 0, PROJECTS_SETTINGS},
                                       {"details of a server", SERVERS_PAGE, "server/weather", "enter", NULL, 0, PROJECTS_SETTINGS},
                                       {"auto mode", AUTO_MODE_PAGE, NULL, NO_KEY, NULL, 0, PROJECTS_SETTINGS},
                                       {"a rule", AUTO_MODE_PAGE, "rule/softDeny/0", "enter", NULL, 0, PROJECTS_SETTINGS},
                                       {"settings", SETTINGS_PAGE, NULL, NO_KEY, NULL, 0, PROJECTS_SETTINGS},
                                       {"the modes", "settings/mode", NULL, NO_KEY, NULL, 0, PROJECTS_SETTINGS},
                                       {"unset the model", SETTINGS_PAGE, "model", "d", NULL, 0, PROJECTS_SETTINGS},
                                       {"choose", MODELS_PAGE, "slot/opus", "enter", NULL, 0, PROJECTS_SETTINGS},
                                       {"give to the login", MODELS_PAGE, "slot/opus", "l", NULL, 0, PROJECTS_SETTINGS},
                                       {"take out", MODELS_PAGE, "place/opus/1", "d", "row Yes, take it out", 0, PROJECTS_SETTINGS},
                                       {"ask before taking out", MODELS_PAGE, "place/opus/0", "d", NULL, 0, PROJECTS_SETTINGS},
                                       {"files with one that is broken", HOME_PAGE, NULL, NO_KEY, NULL, 1, "{ no json"},
                                       {"home with a broken file", HOME_PAGE, NULL, NO_KEY, NULL, 0, "{ no json"},
                                       {"settings with a broken file", SETTINGS_PAGE, NULL, NO_KEY, NULL, 0, "{ no json"},
                                       {"auto mode with a variable", AUTO_MODE_PAGE, NULL, NO_KEY, NULL, 1, NAMING_SETTINGS},
                                       {"home with the key of a helper", HOME_PAGE, NULL, NO_KEY, NULL, 1, HELPER_SETTINGS},
                                       {"home with another provider", HOME_PAGE, NULL, NO_KEY, NULL, 1, ELSEWHERE_SETTINGS},
                                       {"home with a token of the folder", HOME_PAGE, NULL, NO_KEY, NULL, 1, TOKEN_SETTINGS},
                                       {"limits of a damaged record", LIMITS_PAGE, NULL, NO_KEY, NULL, 1, DAMAGED_LIMITS}};
    for (size_t index = 0; index < sizeof SUBJECTS / sizeof *SUBJECTS; index++) {
        static outcome before;
        static outcome whole;
        int failures = check_failures;
        uint64_t attempt = 1;
        int64_t blocks = spisor_memory_live_blocks();
        stand_in.claude = strcmp(SUBJECTS[index].page, APPLICATION_PAGE) == 0 ? NULL : FAKE_CLAUDE_PATH;
        write_scene_file(ORCHARD "/.claude", "settings.json", SUBJECTS[index].projects);
        answer_claude("auth-status.out", login_said_in(SUBJECTS[index].projects));
        if (strcmp(SUBJECTS[index].projects, DAMAGED_LIMITS) == 0) {
            write_scene_file(SETTINGS_FOLDER, "limits.json", "{ no json");
        } else {
            keep_every_limit();
        }
        open_pages(SUBJECTS[index].page);
        look_before(&SUBJECTS[index], &before);
        run_with(&SUBJECTS[index], mode, 0, &whole);
        CHECK(whole.status == SPISOR_OK && !whole.has_failed);
        while (check_failures < failures + MOST_FAILURES && run_failing(&SUBJECTS[index], &before, &whole, mode, attempt)) {
            attempt += attempt < EACH_UP_TO ? 1 : STRIDE;
        }
        CHECK(attempt > 1);
        spisor_memory_release(whole.stored);
        begin_anew(&SUBJECTS[index]);
        close_pages();
        if (spisor_memory_live_blocks() != blocks) {
            fprintf(stderr, "%s%s: %d blocks are kept\n", SUBJECTS[index].label, allocation_failure_mode_name(mode),
                    (int)(spisor_memory_live_blocks() - blocks));
            check_failures++;
        }
    }
}

/** Whether the change of the plugins that was asked for runs, or ran. */
static int was_change_started(void) {
    const claude_asker *asker = scene_now.pages->questions.askers[QUESTION_PLUGIN_CHANGE];
    char *calls = read_scene_file(CLAUDE_ANSWERS, "calls");
    int was_started = asker != NULL && calls != NULL && strstr(calls, "plugin update") != NULL;
    spisor_memory_release(calls);
    return was_started;
}

/** Starts a change with an allocation failing, and answers whether one did. */
static int start_failing(allocation_failure_mode mode, uint64_t attempt) {
    claude_pages *pages = scene_now.pages;
    remove_scene_file(CLAUDE_ANSWERS, "calls");
    CHECK(plugin_work_plan(pages, PLUGIN_UPDATE, "weather@meadow", "user", "weather"));
    fail_allocation(mode, attempt);
    int is_started = plugin_work_start(pages, NULL);
    CHECK(is_started == pages->work.is_running);
    CHECK(page_questions_wait_for_change(&pages->questions, BOOK_PATIENCE_STEPS * 20));
    int has_failed = spisor_memory_failed();
    spisor_memory_fail_at(0);
    CHECK(is_started || !was_change_started());
    pages->work.is_running = 0;
    return has_failed;
}

static void a_change_that_was_started_counts_as_running_whatever_fails(allocation_failure_mode mode) {
    stand_in.claude = FAKE_CLAUDE_PATH;
    answer_claude("plugin-update.out", "{\"outcome\": \"ok\"}\n");
    open_pages(CLAUDE_PLUGINS_PAGE);
    uint64_t attempt = 1;
    while (start_failing(mode, attempt)) {
        attempt++;
    }
    CHECK(attempt > 1);
    fail_allocation(mode, 1);
    CHECK(page_questions_wait_for_change(&scene_now.pages->questions, 0));
    spisor_memory_fail_at(0);
    book_end(&book);
    close_pages();
}

int main(void) {
    spisor_json_use_library_allocator();
    cJSON *declared = declare_defaults();
    offer_everything();
    lay_out_scene(&scene_now, STORED);
    set_scene_variable(&scene_now, "CLAUDE_CODE_LOADER_TOLD", "by the user");
    write_scene_file(USER_FOLDER "/.claude", "settings.json", USERS_SETTINGS);
    sign_in(&scene_now);
    write_scene_file(RECORD, "sessions.json", RECORDED);
    add_servers();
    answer_claude("agents.out", THREE_OPEN);
    answer_claude("plugin-list.out", SOME_PLUGINS);
    in_every_failure_mode(every_page_and_key_answers_whole_or_not);
    in_every_failure_mode(a_change_that_was_started_counts_as_running_whatever_fails);
    remove_scene_file(ORCHARD "/.claude", "settings.json");
    clear_scene(&scene_now);
    spisor_value_release(&defaults);
    cJSON_Delete(declared);
    return check_summary("pages_out_of_memory_test");
}
