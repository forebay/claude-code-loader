#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#define MODEL_SCENE_FOLDER "pages-home"
#include "pages_scene.h"

#include <time.h>

#include "cli/refusal.h"
#include "held_file.h"
#include "page_book.h"
#include "pages/ago.h"
#include "pages/server_rows.h"

#if defined(_WIN32)
#include <direct.h>
#include <io.h>
#define REMOVE_FOLDER _rmdir
#define COPY_HANDLE _dup
#define PUT_HANDLE _dup2
#define HANDLE_OF _fileno
#define SLASH "\\"
#else
#define REMOVE_FOLDER rmdir
#define COPY_HANDLE dup
#define PUT_HANDLE dup2
#define HANDLE_OF fileno
#define SLASH "/"
#endif

#define ON_OPEN_WINDOWS                                                                                               \
    "An open window follows with its next prompt. The new name and the new model's size show only in a new window, "  \
    "and a window that was opened without a login of your own needs a new one to use it. Shorten a long conversation "  \
    "with /compact before you choose a smaller model."
#define UNREADABLE MAP("\"opus\": \"one\"")

typedef struct opened_book {
    pages_scene scene;
    page_book book;
    int hand_over_count;
    int await_count;
    int is_hand_over_refused;
    /** What becomes otherwise while the terminal is another program's, NULL for nothing. */
    void (*meanwhile)(void);
    char stand[128];
    char keys[256];
} opened_book;

static opened_book opened;

static spisor_status keep_stand(void *context, const char *id) {
    (void)context;
    snprintf(opened.stand, sizeof opened.stand, "%s", id);
    return SPISOR_OK;
}

static spisor_status keep_key(void *context, const char *key, const char *label) {
    (void)context, (void)label;
    snprintf(opened.keys + strlen(opened.keys), sizeof opened.keys - strlen(opened.keys), "%s", key);
    return SPISOR_OK;
}

static spisor_status begin_page(void *context, const char *title, const char *beside) {
    opened.keys[0] = '\0';
    return book_title(context, title, beside);
}

static spisor_status hand_over(void *context) {
    (void)context;
    if (opened.is_hand_over_refused) {
        return SPISOR_REFUSED;
    }
    opened.hand_over_count++;
    if (opened.meanwhile != NULL) {
        opened.meanwhile();
    }
    return SPISOR_OK;
}

static spisor_status await_key(void *context, const char *words) {
    (void)context, (void)words;
    CHECK(opened.hand_over_count > 0);
    opened.await_count++;
    return SPISOR_OK;
}

static spisor_status take_bar(void *context, const terminal_bar *bar) {
    char share[16] = "-";
    if (bar->is_known) {
        snprintf(share, sizeof share, "%u", (unsigned)bar->thousandths);
    }
    book_line(context, "bar", (const char *const[]){bar->label, share, bar->detail}, 3);
    return SPISOR_OK;
}

/** Opens the pages of the scene laid out at page. */
static void open_at(const char *page) {
    cJSON *refusal = NULL;
    opened.stand[0] = '\0';
    opened.keys[0] = '\0';
    book_start(&opened.book);
    opened.book.writer.stand = keep_stand;
    opened.book.writer.title = begin_page;
    opened.book.writer.key = keep_key;
    opened.book.writer.bar = take_bar;
    opened.book.writer.hand_over = hand_over;
    opened.book.writer.await_key = await_key;
    opened.hand_over_count = 0;
    opened.await_count = 0;
    make_pages(&opened.scene);
    opened.book.program = claude_pages_program(opened.scene.pages);
    CHECK(claude_pages_open(opened.scene.pages, &opened.book.writer, &refusal));
    check_text(refusal == NULL ? "open" : json_text(refusal, "message"), "open", "the pages");
    cJSON_Delete(refusal);
    book_open(&opened.book, page);
}

static void end_book(void) {
    opened.meanwhile = NULL;
    opened.is_hand_over_refused = 0;
    book_end(&opened.book);
    clear_scene(&opened.scene);
}

/** Waits until the page says text, or no more with is_gone; gives up once book_wait does, whatever failed before. */
static void wait_until(const char *text, int is_gone) {
    int failures = check_failures;
    while ((strstr(opened.book.sheet, text) == NULL) != is_gone && check_failures == failures) {
        book_wait(&opened.book);
    }
}

static void wait_for_text(const char *text) {
    wait_until(text, 0);
    book_expect(&opened.book, text);
}

/** Waits until Claude Code has said what the page seen asks. */
static void wait_for_claude(void) {
    static const char *const ASKED[] = {"Claude Code: asking", "Claude login: asking", "row Sessions | asking", "row Plugins | asking", "told asking"};
    for (size_t index = 0; index < sizeof ASKED / sizeof *ASKED; index++) {
        wait_until(ASKED[index], 1);
    }
}

static void open_home(void) {
    open_at(HOME_PAGE);
    wait_for_claude();
}

static void lay_out(const char *stored) {
    offer_everything();
    lay_out_scene(&opened.scene, stored);
}

static void expect_started(const char *words, const char *label) {
    char *started = opened.scene.started == NULL ? NULL : cJSON_PrintUnformatted(opened.scene.started);
    check_text(started == NULL ? "nothing" : started, words, label);
    cJSON_free(started);
}

static void expect_stored(const char *expected, const char *label) {
    size_t length = 0;
    char *text = (char *)spisor_read_file_reporting(SETTINGS, &length, &(spisor_read_outcome){SPISOR_READ_FAILED});
    cJSON *stored = cJSON_Parse(text);
    char *map = cJSON_PrintUnformatted(member(member(stored, "routing"), "modelMap"));
    check_text(map == NULL ? "nothing" : map, expected, label);
    cJSON_free(map);
    cJSON_Delete(stored);
    spisor_memory_release(text);
}

/* Home. */

static void home_tells_what_the_files_know(void) {
    lay_out(MAP("\"opus\": [" ONE ", " LOGIN "], \"haiku\": [" GRAIN ", " LOGIN "]"));
    sign_in(&opened.scene);
    record_session(20);
    write_scene_file(USER_FOLDER "/.claude", "settings.json", "{\"model\": \"opus\", \"permissions\": {\"defaultMode\": \"plan\"}}");
    open_home();
    check_text(opened.book.sheet,
               "title  | Claude Code 2.1.358\n"
               "text ~/orchard on main. Claude login: there, until Jan 14 at the latest.\n"
               "row Start | with Opus, in plan mode\n"
               "row Continue | Fix the gate, in this folder, 20 minutes ago\n"
               "heading \n"
               "row Opus | Stone One | of Plum | " ON_OPEN_WINDOWS "\n"
               "row Sonnet | Stone One | of Plum, nothing chosen | In auto mode Claude Code has Sonnet check what it is about to do, "
               "and Stone One answers for Sonnet now. You can give Sonnet to your Claude login: parts of the conversation then go to "
               "Anthropic. If you do not, Claude Code may ask you each time instead.\n"
               "row Haiku | gone, now Claude login | Grain is not there any more | Grain is not there any more, so your Claude login "
               "answers, which you put behind it.\n"
               "row Fable | Stone One | of Plum, nothing chosen | " ON_OPEN_WINDOWS "\n"
               "heading \n"
               "row Sessions | none open\n"
               "row Plugins | 0 on\n"
               "row Servers | none added\n"
               "row Auto mode | asks Stone One\n"
               "row Settings | Opus, plan mode\n"
               "row Providers | 2 on\n"
               "row spisor plugins | 3 on\n",
               "home");
    check_text(opened.keys, "cmspvaltiogr", "the keys of the page");
    end_book();
}

static void with_nothing_chosen_the_login_answers_each(void) {
    lay_out(NULL);
    sign_in(&opened.scene);
    open_home();
    book_expect(&opened.book, "row Start | a new session in this folder\n");
    book_expect(&opened.book, "row Continue | the last session of this folder, if there is one\n");
    book_expect(&opened.book, "row Opus | Claude login |  | Nothing is chosen, so your Claude login answers each of them.\n");
    book_expect(&opened.book, "row Providers | 2 on\nrow spisor plugins | 3 on\n");
    book_expect_not(&opened.book, "nobody answers");
    end_book();
}

static void where_nobody_answers_a_provider_is_offered_first(void) {
    lay_out(NULL);
    stand_in.provider_count = 0;
    answer_claude("auth-status.out", SIGNED_OUT);
    open_home();
    book_expect(&opened.book, "Claude login: none.\nrow Sign in to Claude | nobody answers yet | With a Claude login "
                              "nothing has to be chosen.\nrow Add a provider\n");
    book_expect(&opened.book, "row Start |");
    book_expect(&opened.book, "row Opus | nobody |");
    book_expect(&opened.book, "row Providers | none yet\n");
    book_choose(&opened.book, "add");
    book_expect(&opened.book, "title forebay/add\n");
    end_book();
    lay_out(NULL);
    open_home();
    book_choose(&opened.book, "choose");
    book_expect(&opened.book, "title Models\nrow Opus |  | nobody answers | Nothing is chosen, so nobody answers. Choose a model, or sign in");
    end_book();
}

static void start_and_continue_end_the_pages_with_their_words(void) {
    lay_out(NULL);
    sign_in(&opened.scene);
    open_home();
    expect_started("nothing", "before a key");
    book_choose(&opened.book, "start");
    expect_started("[]", "Start");
    book_choose(&opened.book, "continue");
    expect_started("[\"--continue\"]", "Continue");
    book_press(&opened.book, "start", "c");
    expect_started("[\"--continue\"]", "the key of Continue");
    end_book();
}

static void a_start_the_settings_forbid_is_told_before_it(void) {
    lay_out(NULL);
    sign_in(&opened.scene);
    write_scene_file(USER_FOLDER "/.claude", "settings.json", "{\"env\": {\"CLAUDE_CODE_USE_BEDROCK\": \"1\"}}");
    open_home();
    book_expect(&opened.book, "row Start | not possible with your settings | ");
    book_expect(&opened.book, "CLAUDE_CODE_USE_BEDROCK");
    book_expect_not(&opened.book, "nothing was started");
    book_expect_keys(&opened.book, "start", "enter look again");
    check_text(opened.keys, "mspvaltiogr", "no key continues");
    book_press(&opened.book, "start", "c");
    book_choose(&opened.book, "start");
    expect_started("nothing", "a start that is refused");
    write_scene_file(USER_FOLDER "/.claude", "settings.json", "{}");
    book_choose(&opened.book, "start");
    book_expect(&opened.book, "row Start | a new session in this folder\n");
    end_book();
}

static void in_a_folder_that_is_gone_the_pages_stand(void) {
    static const char *const GONE_FOLDER = "the folder you are in is gone or may not be read, so nothing was started";
    lay_out(NULL);
    opened.scene.session.folder = NULL;
    opened.scene.start_refusal = cli_refusal(&GONE_FOLDER, 1, "go into another folder and start again");
    open_home();
    book_expect(&opened.book, "text a folder that is gone. Claude login: ");
    book_expect(&opened.book, "not possible here | The folder you are in is gone or may not be read. Go into another folder");
    book_expect(&opened.book, "row Servers | cannot be read\n");
    book_choose(&opened.book, "continue");
    expect_started("nothing", "without a folder");
    end_book();
}

static void what_cannot_be_read_does_not_end_the_pages(void) {
    lay_out(UNREADABLE);
    write_scene_file(USER_FOLDER "/.claude", "settings.json", "{ no json");
    open_home();
    book_expect(&opened.book, "row Models | cannot be read | ");
    book_expect(&opened.book, "row Start | not possible with your settings | ");
    end_book();
    lay_out(NULL);
    stand_in.plugins_refusal = "the settings of the plugins are no JSON";
    open_home();
    book_expect(&opened.book, "row spisor plugins | cannot be read | The settings of the plugins are no JSON. Mend the file.\n");
    book_expect(&opened.book, "row Models | cannot be read | The settings of the plugins are no JSON.");
    end_book();
}

static void providers_that_are_asked_yet_are_told_as_such(void) {
    lay_out(MAP("\"opus\": [" ONE "]"));
    stand_in.is_read = 0;
    open_home();
    book_expect(&opened.book, "row Providers | asking\n");
    book_expect_not(&opened.book, "not there any more");
    stand_in.is_read = 1;
    stand_in.providers[0] = (offered_provider){"plum-connector", {{NULL, NULL, NULL}}};
    CHECK(stand_in.chooser->changed(stand_in.chooser->context) == SPISOR_OK);
    book_wait(&opened.book);
    book_expect(&opened.book, "row Providers | 2 on, asking plum-connector\n");
    book_expect_not(&opened.book, "not there any more");
    stand_in.providers[0] = (offered_provider){"Plum", {{"plum:two", "Stone Two", "two"}}};
    CHECK(stand_in.chooser->changed(stand_in.chooser->context) == SPISOR_OK);
    book_wait(&opened.book);
    book_expect(&opened.book, "row Opus | gone, now nobody | Stone One is not there any more | ");
    end_book();
}

static void a_row_leads_to_its_page_and_back(void) {
    lay_out(MAP("\"opus\": [" ONE "]"));
    open_home();
    book_choose(&opened.book, "slot/haiku");
    book_expect(&opened.book, "title Models\n");
    check_text(opened.stand, "slot/haiku", "where the cursor stands");
    book_escape(&opened.book);
    book_press(&opened.book, "start", "i");
    book_expect(&opened.book, "title forebay/providers\n");
    set_settings(MAP("\"opus\": [" TWO "]"));
    book_escape(&opened.book);
    book_expect(&opened.book, "row Opus | Stone Two | of Plum | ");
    book_press(&opened.book, "start", "o");
    book_expect(&opened.book, "title ");
    book_expect_not(&opened.book, "row Start");
    end_book();
}

/* Claude Code itself: its version, its login, and the way to get it. */

#define VENDORS_FOLDER WHOLE_SCENE "/vendor"
#if defined(_WIN32)
#define INSTALL_COMMAND "irm https://claude.ai/install.ps1 | iex"
#define INSTALL_CALL "-Command " INSTALL_COMMAND "\n"
#else
#define INSTALL_COMMAND "curl -fsSL https://claude.ai/install.sh | bash"
#define INSTALL_CALL "-fsSL https://claude.ai/install.sh\n"
#endif

static void expect_calls(const char *expected, int is_there) {
    char *calls = read_scene_file(CLAUDE_ANSWERS, "calls");
    if ((calls != NULL && strstr(calls, expected) != NULL) != is_there) {
        fprintf(stderr, "`%s` was %scalled: %s\n", expected, is_there ? "not " : "", calls == NULL ? "nothing" : calls);
        check_failures++;
    }
    spisor_memory_release(calls);
}

static void sign_in_meanwhile(void) {
    expect_calls("auth login", 0);
    answer_claude("auth-status.out", SIGNED_IN);
    sign_in(&opened.scene);
}

static void signing_in_hands_the_terminal_over_and_asks_anew(void) {
    lay_out(NULL);
    answer_claude("auth-status.out", SIGNED_OUT);
    opened.meanwhile = sign_in_meanwhile;
    open_home();
    book_expect(&opened.book, "Claude login: none.");
    book_choose(&opened.book, "sign-in");
    check_text(opened.stand, "start", "where the cursor stands");
    while (strstr(opened.book.sheet, "none, asked again") != NULL || strstr(opened.book.sheet, ": asking") != NULL) {
        book_wait(&opened.book);
    }
    expect_calls("auth login", 1);
    CHECK(opened.hand_over_count == 1 && opened.await_count == 0);
    book_expect(&opened.book, "Claude login: there, until Jan 14 at the latest.\nrow Start |");
    book_expect(&opened.book, "row Opus | Claude login |");
    end_book();
}

static void a_sign_in_that_fails_leaves_its_words_and_is_said(void) {
    lay_out(NULL);
    answer_claude("auth-status.out", SIGNED_OUT);
    answer_claude("auth-login.code", "1");
    open_home();
    book_press(&opened.book, "start", "g");
    CHECK(opened.hand_over_count == 1 && opened.await_count == 1);
    book_expect(&opened.book, "status The sign-in ended before it was done.");
    end_book();
}

static void where_the_terminal_is_not_handed_over_nothing_is_started(void) {
    lay_out(NULL);
    answer_claude("auth-status.out", SIGNED_OUT);
    opened.is_hand_over_refused = 1;
    open_home();
    book_choose(&opened.book, "sign-in");
    book_expect(&opened.book, "status The terminal could not be handed over, so nothing was started.");
    expect_calls("auth login", 0);
    end_book();
}

static void a_login_without_an_end_is_told_without_one(void) {
    lay_out(NULL);
    answer_claude("auth-status.out", "{\"loggedIn\": true, \"authMethod\": \"oauth_token\", \"loginExpiresAt\": null}");
    sign_in(&opened.scene);
    open_home();
    book_expect(&opened.book, "Claude login: there.\n");
    end_book();
}

static void a_claude_that_hangs_leaves_the_page_usable(void) {
    lay_out(NULL);
    answer_claude("version.hang", "");
    open_at(HOME_PAGE);
    book_expect(&opened.book, "title  | Claude Code: asking\ntext ~/orchard on main. Claude login: asking.\n");
    book_choose(&opened.book, "sign-in");
    book_expect(&opened.book, "status How to sign in is known once Claude Code has answered. Press r to ask it again.");
    CHECK(opened.hand_over_count == 0);
    book_choose(&opened.book, "start");
    expect_started("[]", "a start while it is asked");
    int64_t before = now_milliseconds();
    end_book();
    CHECK(now_milliseconds() - before < 20000);
}

static void a_question_that_fails_is_said_and_asked_again(void) {
    lay_out(NULL);
    answer_claude("auth-status.code", "1");
    answer_claude("auth-status.err", "the disk is full\n");
    answer_claude("auth-status.out", "");
    open_home();
    book_expect(&opened.book, "Claude login: no answer, r asks again.\n");
    book_expect(&opened.book, "the disk is full");
    book_expect(&opened.book, "You can start Claude Code anyway.");
    remove_scene_file(CLAUDE_ANSWERS, "auth-status.code");
    remove_scene_file(CLAUDE_ANSWERS, "auth-status.err");
    answer_claude("auth-status.out", SIGNED_IN);
    sign_in(&opened.scene);
    book_press(&opened.book, "start", "r");
    wait_for_claude();
    while (strstr(opened.book.sheet, "no answer") != NULL) {
        book_wait(&opened.book);
    }
    book_expect(&opened.book, "Claude login: there, until Jan 14 at the latest.\n");
    book_expect_not(&opened.book, "status ");
    end_book();
}

static void a_missing_claude_is_offered_once_and_noticed_when_it_comes(void) {
    lay_out(NULL);
    stand_in.claude = NULL;
    open_at(HOME_PAGE);
    check_text(book_page(&opened.book), HOME_PAGE, "no question opens by itself");
    book_choose(&opened.book, "application");
    book_expect(&opened.book, "title Install Claude Code?\ntext Claude Code is not on this computer. Its vendor installs it with:\n");
    book_expect(&opened.book, "text It was not found on your PATH or at ");
    book_expect(&opened.book, "text " INSTALL_COMMAND "\n");
    book_choose(&opened.book, "no");
    book_expect(&opened.book, "title  | Claude Code is not there\n");
    book_expect(&opened.book, "row Install Claude Code | it is not on this computer | It was not found on your PATH or at ~");
    book_expect(&opened.book, "row Start | not possible here | Claude Code was not found on your PATH or at ~");
    book_choose(&opened.book, "application");
    book_expect(&opened.book, "title Install Claude Code?\n");
    book_escape(&opened.book);
    stand_in.claude = FAKE_CLAUDE_PATH;
    book_press(&opened.book, "start", "r");
    wait_for_claude();
    book_expect(&opened.book, "title  | Claude Code 2.1.358\n");
    book_expect(&opened.book, "row Start | a new session in this folder\n");
    book_expect_not(&opened.book, "Install Claude Code");
    CHECK(opened.hand_over_count == 0);
    end_book();
}

static void a_search_that_is_refused_is_not_taken_for_none(void) {
    lay_out(NULL);
    stand_in.claude = NULL;
    stand_in.search_refusal = "a folder of your PATH cannot be read";
    open_at(HOME_PAGE);
    book_expect(&opened.book, "title  | Claude Code: not known\n");
    book_expect(&opened.book, "row Start | not known | A folder of your PATH cannot be read. Make it readable.\n");
    book_expect_keys(&opened.book, "start", "enter look again");
    book_expect_not(&opened.book, "not on this computer");
    book_expect_not(&opened.book, "Install Claude Code");
    book_open(&opened.book, "claude/get");
    book_expect_not(&opened.book, INSTALL_COMMAND);
    book_expect(&opened.book, "A folder of your PATH cannot be read. Make it readable.");
    book_escape(&opened.book);
    stand_in.search_refusal = NULL;
    stand_in.claude = FAKE_CLAUDE_PATH;
    book_choose(&opened.book, "start");
    wait_for_claude();
    book_expect(&opened.book, "title  | Claude Code 2.1.358\n");
    end_book();
}

/** Has the vendor's command find stand-ins alone, and never the vendor. */
static void lay_out_vendors_command(void) {
#if defined(_WIN32)
    place_program(VENDORS_FOLDER "/System32/WindowsPowerShell/v1.0", "powershell.exe");
    set_scene_variable(&opened.scene, "SystemRoot", VENDORS_FOLDER);
#else
    place_program(VENDORS_FOLDER, "curl");
    place_program(VENDORS_FOLDER, "bash");
#endif
    set_scene_variable(&opened.scene, "PATH", VENDORS_FOLDER);
}

static void install_meanwhile(void) {
    expect_calls(INSTALL_CALL, 0);
    stand_in.claude = FAKE_CLAUDE_PATH;
}

static void claude_is_installed_after_a_yes_alone(void) {
    lay_out(NULL);
    lay_out_vendors_command();
    stand_in.claude = NULL;
    open_at(HOME_PAGE);
    book_choose(&opened.book, "application");
    expect_calls(INSTALL_CALL, 0);
    book_choose(&opened.book, "yes");
    expect_calls(INSTALL_CALL, 1);
    CHECK(opened.hand_over_count == 1 && opened.await_count == 1);
    CHECK(stand_in.registered_count == 0);
    check_text(opened.stand, "no", "where the cursor stands");
    book_expect(&opened.book, "text The command ended, and Claude Code is still not on this computer.");
    remove_scene_file(CLAUDE_ANSWERS, "calls");
    opened.meanwhile = install_meanwhile;
    book_choose(&opened.book, "yes");
    wait_for_claude();
    book_expect(&opened.book, "title  | Claude Code 2.1.358\n");
    CHECK(stand_in.registered_count == 1);
    end_book();
}

static void an_installed_claude_the_loader_cannot_be_entered_in_is_said(void) {
    lay_out(NULL);
    lay_out_vendors_command();
    stand_in.claude = NULL;
    stand_in.unregistered = "the disk is full";
    open_at(HOME_PAGE);
    book_choose(&opened.book, "application");
    opened.meanwhile = install_meanwhile;
    book_choose(&opened.book, "yes");
    book_expect(&opened.book, "status Claude Code is there, but cc is not entered in it yet: The disk is full. Free some of it. "
                              "The next start tries it again.\n");
    CHECK(stand_in.registered_count == 1 && opened.book.status_role == TERMINAL_ROLE_DANGER_TEXT);
    wait_for_claude();
    book_expect(&opened.book, "title  | Claude Code 2.1.358\n");
    end_book();
}

static void a_command_that_cannot_be_started_is_said(void) {
#if defined(_WIN32)
    lay_out(NULL);
    set_scene_variable(&opened.scene, "SystemRoot", WHOLE_SCENE "/nowhere");
    stand_in.claude = NULL;
    open_at(HOME_PAGE);
    book_choose(&opened.book, "application");
    book_choose(&opened.book, "yes");
    book_expect(&opened.book, "title Install Claude Code?\ntext Claude Code is not on this computer.");
    book_expect(&opened.book, "status ");
    CHECK(opened.book.status_role == TERMINAL_ROLE_DANGER_TEXT && opened.await_count == 0);
    CHECK(stand_in.registered_count == 0);
    end_book();
#endif
}

static void update_meanwhile(void) {
    expect_calls("update\n", 0);
    answer_claude("version.out", "2.1.358 (Claude Code)\n");
}

static void a_claude_that_is_too_old_is_updated_after_a_yes(void) {
    lay_out(NULL);
    answer_claude("version.out", "2.1.310 (Claude Code)\n");
    open_at(HOME_PAGE);
    while (strstr(opened.book.sheet, "Claude Code: asking") != NULL) {
        book_wait(&opened.book);
    }
    check_text(book_page(&opened.book), HOME_PAGE, "no question opens by itself");
    book_choose(&opened.book, "application");
    book_expect(&opened.book, "title Update Claude Code?\ntext Claude Code is 2.1.310. cc needs 2.1.325 or later. Its vendor updates it with:\n"
                              "text claude update\n");
    book_choose(&opened.book, "no");
    book_expect(&opened.book, "row Update Claude Code | 2.1.310 is too old | cc needs 2.1.325 or later. ");
    expect_calls("auth status", 0);
    book_choose(&opened.book, "application");
    opened.meanwhile = update_meanwhile;
    book_choose(&opened.book, "yes");
    expect_calls("update\n", 1);
    wait_for_claude();
    book_expect(&opened.book, "title  | Claude Code 2.1.358\n");
    book_expect_not(&opened.book, "Update Claude Code");
    CHECK(stand_in.registered_count == 1);
    end_book();
}

/* The sessions. */

static void lay_out_sessions(const char *open, const char *recorded) {
    lay_out(NULL);
    answer_claude("agents.out", open);
    write_scene_file(RECORD, "sessions.json", recorded);
    CHECK(spisor_make_directories(MEADOW) == SPISOR_OK);
}

static void open_sessions_page(void);

static void a_damaged_record_is_not_taken_for_none(void) {
    static const char *const DAMAGED[] = {"[{\"id\": \"quince\"", "{\"id\": \"quince\"}"};
    for (size_t index = 0; index < 2; index++) {
        lay_out_sessions("[]", DAMAGED[index]);
        open_sessions_page();
        book_expect(&opened.book, "The record of your earlier sessions is damaged. The next session that starts begins it anew.\n"
                                  "text No session is open.\n");
        end_book();
    }
}

static void open_sessions_page(void) {
    open_at(SESSIONS_PAGE);
    wait_for_claude();
}

static void sessions_are_told_by_where_they_are(void) {
    lay_out_sessions(THREE_OPEN, RECORDED);
    open_sessions_page();
    book_expect(&opened.book, "title Sessions | asked ");
    book_expect(&opened.book, "heading Open now\n"
                              "row Paint the fence | ~/meadow | waits for your permission | It waits for your permission in another "
                              "terminal, in ~/meadow. Go there to answer it: it cannot be brought here.\n"
                              "row Fix the gate | ~/orchard | busy | It is open in another terminal, in ~/orchard. It cannot be brought "
                              "here.\n"
                              "heading In the background\n"
                              "row Count the apples | ~/orchard | done | ");
    book_expect(&opened.book, "heading Earlier\nrow Plant the quince | ~/orchard | ");
    book_expect(&opened.book, " | opus | It goes on in ~/orchard.\nrow no title, 4f1c9a | ~/meadow | ");
    book_expect(&opened.book, "search sessions\n");
    check_text(opened.keys, "nfr", "the keys of the page");
    end_book();
}

static void enter_says_where_an_open_one_is_and_starts_nothing(void) {
    lay_out_sessions(THREE_OPEN, RECORDED);
    open_sessions_page();
    book_choose(&opened.book, "open/fence");
    book_expect(&opened.book, "status It waits for your permission in another terminal, in ~/meadow. Go there to answer it: it cannot be brought here.");
    CHECK(opened.hand_over_count == 0);
    expect_started("nothing", "one open elsewhere");
    end_book();
}

static void one_in_the_background_comes_here_and_the_page_asks_anew(void) {
    lay_out_sessions(THREE_OPEN, RECORDED);
    open_sessions_page();
    answer_claude("agents.out", "[]\n");
    book_choose(&opened.book, "open/apples");
    CHECK(opened.hand_over_count == 1 && opened.await_count == 0);
    expect_calls("attach 7c5", 1);
    while (strstr(opened.book.sheet, "Count the apples") != NULL) {
        book_wait(&opened.book);
    }
    book_expect(&opened.book, "row Fix the gate | ~/orchard | ");
    expect_started("nothing", "one in the background");
    end_book();
}

static void an_earlier_one_goes_on_in_its_own_folder(void) {
    lay_out_sessions("[]", RECORDED);
    open_sessions_page();
    book_choose(&opened.book, "earlier/4f1c9a77");
    expect_started("[\"--resume\",\"4f1c9a77\"]", "an earlier one");
    check_text(opened.scene.started_in, MEADOW, "the folder it is started in");
    end_book();
    lay_out_sessions("[]", "[" SEEN("a", USER_FOLDER "/felled", "\"Fell the oak\"") "]");
    open_sessions_page();
    book_choose(&opened.book, "earlier/a");
    book_expect(&opened.book, "status Its folder is gone, so it was not taken up: ~/felled");
    expect_started("nothing", "one whose folder is gone");
    end_book();
}

static void where_the_open_ones_are_not_known_that_is_said(void) {
    lay_out_sessions("", RECORDED);
    answer_claude("agents.code", "1");
    answer_claude("agents.err", "the disk is full\n");
    open_sessions_page();
    book_expect(&opened.book, "heading Open now\nrow no answer, r asks again | ");
    book_expect(&opened.book, "the disk is full");
    book_expect(&opened.book, "row Fix the gate | ~/orchard | ");
    book_expect(&opened.book, "It goes on in ~/orchard. It may still be open: take it up only when you know that it is closed.");
    remove_scene_file(CLAUDE_ANSWERS, "agents.code");
    remove_scene_file(CLAUDE_ANSWERS, "agents.err");
    answer_claude("agents.out", THREE_OPEN);
    book_choose(&opened.book, "again");
    while (strstr(opened.book.sheet, "Paint the fence") == NULL) {
        book_wait(&opened.book);
    }
    book_expect_not(&opened.book, "It may still be open");
    end_book();
}

static void the_earlier_ones_stand_while_the_open_ones_are_asked(void) {
    lay_out_sessions("[]", RECORDED);
    answer_claude("agents.hang", "");
    open_at(SESSIONS_PAGE);
    book_expect(&opened.book, "title Sessions | asking\nheading Open now\ntold asking\nheading Earlier\nrow Fix the gate");
    end_book();
}

static void where_there_is_none_a_new_one_is_offered(void) {
    lay_out_sessions("[]", "[]");
    open_sessions_page();
    book_expect(&opened.book, "text No session is open, and none was started since cc is installed.\nrow Start a new one\n");
    book_choose(&opened.book, "new");
    expect_started("[]", "a new one");
    end_book();
}

static void the_page_can_show_this_folder_alone(void) {
    lay_out_sessions(THREE_OPEN, RECORDED);
    open_sessions_page();
    book_press(&opened.book, "open/fence", "f");
    book_expect_not(&opened.book, "~/meadow");
    book_expect(&opened.book, "row Plant the quince");
    book_press(&opened.book, "open/gate", "f");
    book_expect(&opened.book, "~/meadow");
    end_book();
}

static void a_record_that_cannot_be_read_is_said(void) {
    lay_out_sessions("[]", "[]");
    remove_scene_file(RECORD, "sessions.json");
    CHECK(spisor_make_directories(RECORD "/sessions.json") == SPISOR_OK);
    open_sessions_page();
    book_expect(&opened.book, "The record of your earlier sessions cannot be read. Look whether another program holds it.\ntext No session is open.\n");
    end_book();
    CHECK(REMOVE_FOLDER(RECORD "/sessions.json") == 0);
}

static void sessions_no_key_can_name_are_told_alone(void) {
    lay_out_sessions("[" AGENT("interactive", "gate", "One", ORCHARD, "\"status\": \"idle\"") ", "
                     AGENT("interactive", "gate", "Two", ORCHARD, "\"status\": \"idle\"") ", "
                     "{\"kind\": \"interactive\", \"status\": \"a new state\"}]", "[]");
    open_sessions_page();
    book_expect(&opened.book, "row One | ~/orchard | idle | ");
    book_expect(&opened.book, "told Two | ~/orchard | idle | ");
    book_expect(&opened.book, "told no title | a folder not told | not known | ");
    end_book();
}

static void home_tells_which_sessions_wait_and_leads_to_them(void) {
    lay_out_sessions(THREE_OPEN, RECORDED);
    open_home();
    book_expect(&opened.book, "heading \nrow Paint the fence | your permission, in ~/meadow\nheading \n");
    book_expect(&opened.book, "row Sessions | 2 open, 1 in the background\n");
    book_choose(&opened.book, "open/fence");
    check_text(book_page(&opened.book), SESSIONS_PAGE, "the page of the waiting session");
    check_text(opened.stand, "open/fence", "where the cursor stands");
    end_book();
}

/* A folder that says how to sign in. */

#define PROJECTS_FILE "~" SLASH "orchard" SLASH ".claude" SLASH "settings.json"
#define SETTINGS_FOLDER_OF(place) place "/.claude"

static void set_projects_settings(const char *text) {
    write_scene_file(SETTINGS_FOLDER_OF(ORCHARD), "settings.json", text);
}

#define LOGIN_BY(method) "{\"loggedIn\": true, \"authMethod\": \"" method "\", \"apiProvider\": \"firstParty\", \"loginExpiresAt\": null}"
#define BY_BEDROCK "{\"loggedIn\": true, \"authMethod\": \"third_party\", \"apiProvider\": \"bedrock\", \"loginExpiresAt\": null}"
#define HELPER_SETTINGS "{\"apiKeyHelper\": \"no-such-helper\"}"
#define BEDROCK_SETTINGS "{\"env\": {\"CLAUDE_CODE_USE_BEDROCK\": \"1\"}}"
#define INSTEAD "text ~/orchard on main. Instead of a Claude login: "
#define BY_THIS_FOLDER ", set by this folder's settings, " PROJECTS_FILE ".\n"

/** Lays out a folder whose settings are projects, NULL for none, and a Claude Code that says answer of its login. */
static void lay_out_login(const char *stored, const char *projects, const char *answer) {
    lay_out(stored);
    answer_claude("auth-status.out", answer);
    if (projects != NULL) {
        set_projects_settings(projects);
    }
}

static void keep_login(const char *tokens) {
    write_scene_file(USER_FOLDER "/.claude", ".credentials.json", tokens);
}

/** Has the user signed in to Claude, by the file Claude Code keeps its tokens in. */
static void keep_tokens(void) {
    keep_login("{\"claudeAiOauth\": {\"accessToken\": \"invented\", \"refreshToken\": \"invented\", \"expiresAt\": 1, "
               "\"scopes\": [\"user:inference\"]}}");
}

static void end_login(void) {
    end_book();
    remove_scene_file(SETTINGS_FOLDER_OF(ORCHARD), "settings.json");
}

/* The limits. */

#define MINUTE 60000.0
#define WHOSE_LIMITS "text Your Claude login, the one that answered last:\n"

/** Has a week told minutes ago that is new again in an hour, or was an hour ago, and what is said of it as it is in `said`. */
static void keep_week(double minutes, int is_over, char said[128]) {
    char renewed[32];
    char told[MOMENT_SIZE];
    char coming[MOMENT_SIZE];
    int64_t now = now_milliseconds();
    int64_t renewal = (now / 1000 + (is_over ? -3600 : 3600)) * 1000;
    int64_t then = now - (int64_t)(minutes * MINUTE);
    snprintf(renewed, sizeof renewed, "%lld", (long long)(renewal / 1000));
    keep_limits((const forebay_pair[]){{WEEK_HEADER "utilization", "0.62"}, {WEEK_HEADER "reset", renewed}}, 2, (double)then);
    if (is_over) {
        moment_said(told, renewal, now);
        snprintf(said, 128, "bar Week | - | new since %s, no number came since\n", told);
        return;
    }
    time_said(told, then);
    coming_said(coming, renewal, now);
    snprintf(said, 128, "bar Week | 620 | as of %s, new %s\n", told, coming);
}

static void keep_nothing_but_hours(void) {
    remove_scene_file(SETTINGS_FOLDER, "limits.json");
    keep_limits(&(forebay_pair){FIVE_HOURS_HEADER "utilization", "0.3"}, 1, (double)now_milliseconds());
}

/** said, of the login it is of, as Home has it. */
static void expect_week_on_home(const char *said) {
    char whole[256];
    const char *detail = strrchr(said, '|') + 2;
    snprintf(whole, sizeof whole, "%.*sthe login that answered last: %s", (int)(detail - said), said, detail);
    book_expect(&opened.book, whole);
}

static void home_tells_the_week_only_while_a_claude_login_pays(void) {
    static const char *const PROJECTS[] = {"{\"env\": {\"ANTHROPIC_API_KEY\": \"an-invented-key\"}}", "{\"env\": {\"ANTHROPIC_AUTH_TOKEN\": \"an-invented-token\"}}",
                                           BEDROCK_SETTINGS};
    char said[128];
    for (size_t index = 0; index < sizeof PROJECTS / sizeof *PROJECTS; index++) {
        lay_out_login(NULL, PROJECTS[index], SIGNED_IN);
        sign_in(&opened.scene);
        keep_week(0, 0, said);
        open_home();
        book_expect_not(&opened.book, "bar ");
        end_login();
    }
    lay_out_login(NULL, NULL, SIGNED_OUT);
    keep_week(0, 0, said);
    open_home();
    book_expect_not(&opened.book, "bar ");
    end_login();
}

static void home_tells_the_week_once_it_is_known(void) {
    char said[128];
    lay_out(NULL);
    sign_in(&opened.scene);
    open_home();
    book_expect_not(&opened.book, "bar ");
    keep_week(0, 0, said);
    book_press(&opened.book, "start", "r");
    wait_for_claude();
    expect_week_on_home(said);
    remove_scene_file(SETTINGS_FOLDER, "limits.json");
    keep_week(120, 1, said);
    book_press(&opened.book, "start", "r");
    wait_for_claude();
    expect_week_on_home(said);
    write_scene_file(SETTINGS_FOLDER, "limits.json", "{ no json");
    book_press(&opened.book, "start", "r");
    wait_for_claude();
    book_expect(&opened.book, "bar Week | - | the kept numbers cannot be read\n");
    keep_nothing_but_hours();
    book_press(&opened.book, "start", "r");
    wait_for_claude();
    book_expect_not(&opened.book, "bar ");
    end_book();
}

static void limits_tells_whose_words_the_numbers_are(void) {
    char said[128];
    lay_out(NULL);
    keep_week(0, 0, said);
    open_at(HOME_PAGE);
    wait_for_claude();
    book_press(&opened.book, "start", "l");
    check_text(book_page(&opened.book), LIMITS_PAGE, "where the key leads");
    book_expect(&opened.book, "title Limits\n" WHOSE_LIMITS);
    book_expect(&opened.book, said);
    book_expect(&opened.book, "text The numbers of `/usage`, as Anthropic told them with that answer. cc counts nothing itself and "
                              "asks nobody for them: the next answer brings new ones.\n");
    book_expect_not(&opened.book, "5 hours");
    book_expect_not(&opened.book, "One model");
    book_expect_not(&opened.book, "Claude does not tell which model");
    check_text(opened.keys, "r", "the keys of the page");
    book_choose(&opened.book, "accounts");
    book_expect(&opened.book, "title forebay/accounts\n");
    end_book();
}

static void limits_tells_the_window_and_the_model_that_came(void) {
    lay_out(NULL);
    keep_limits((const forebay_pair[]){{FIVE_HOURS_HEADER "utilization", "0.3"},
                                       {MODELS_HEADER, "{\"others\": {\"a1b2\": {\"utilization\": 0.91}}}"}},
                2, (double)now_milliseconds());
    open_at(LIMITS_PAGE);
    book_expect(&opened.book, "bar 5 hours | 300 | as of ");
    book_expect(&opened.book, "bar One model, a week | 910 | as of ");
    book_expect(&opened.book, "Claude does not tell which model has a week of its own.\n");
    book_expect_not(&opened.book, "a1b2");
    end_book();
}

static void no_number_an_unreadable_one_and_a_strange_one_are_three_sentences(void) {
    lay_out(NULL);
    open_at(LIMITS_PAGE);
    book_expect(&opened.book, WHOSE_LIMITS "text No number yet. It comes with the first answer of a session.\n");
    book_expect_not(&opened.book, "bar ");
    write_scene_file(SETTINGS_FOLDER, "limits.json", "{ no json");
    book_press(&opened.book, "accounts", "r");
    book_expect(&opened.book, WHOSE_LIMITS "text The kept numbers are damaged. The next answer writes them anew.\n");
    write_scene_file(SETTINGS_FOLDER, "limits.json", "{\"format\": 7, \"headers\": {}}");
    book_press(&opened.book, "accounts", "r");
    book_expect(&opened.book, WHOSE_LIMITS "text Another version of forebay wrote the kept numbers, so they cannot be read here.\n");
    book_expect_not(&opened.book, "writes them anew");
    book_expect_not(&opened.book, "bar ");
    remove_scene_file(SETTINGS_FOLDER, "limits.json");
    keep_limits(&(forebay_pair){WEEK_HEADER "utilization", "much"}, 1, (double)now_milliseconds());
    book_press(&opened.book, "accounts", "r");
    book_expect(&opened.book, "bar Week | - | told in a form cc does not know, as of ");
    book_expect_not(&opened.book, "No number yet");
    end_book();
}

static void looking_at_the_limits_again_asks_nobody(void) {
    lay_out(NULL);
    open_at(LIMITS_PAGE);
    book_press(&opened.book, "accounts", "r");
    book_press(&opened.book, "accounts", "r");
    char *calls = read_scene_file(CLAUDE_ANSWERS, "calls");
    CHECK(calls == NULL);
    spisor_memory_release(calls);
    end_book();
}

static void moments_are_told_as_people_say_them(void) {
    static const struct {
        int day;
        int hour;
        const char *said;
    } CASES[] = {{17, 9, "today 09:05"}, {16, 23, "Wed 23:05"}, {12, 9, "Sat 09:05"}, {10, 9, "Dec 10"}};
    struct tm now = {.tm_year = 126, .tm_mon = 11, .tm_mday = 17, .tm_hour = 14, .tm_isdst = -1};
    int64_t moment = (int64_t)mktime(&now) * 1000;
    for (size_t index = 0; index < sizeof CASES / sizeof *CASES; index++) {
        char said[MOMENT_SIZE];
        struct tm then = {.tm_year = 126, .tm_mon = 11, .tm_mday = CASES[index].day, .tm_hour = CASES[index].hour, .tm_min = 5, .tm_isdst = -1};
        moment_said(said, (int64_t)mktime(&then) * 1000, moment);
        check_text(said, CASES[index].said, "a moment");
    }
}

/* The plugins of Claude Code. */

static void open_plugins_page(void) {
    lay_out(NULL);
    answer_claude("plugin-list.out", SOME_PLUGINS);
    open_at(CLAUDE_PLUGINS_PAGE);
    wait_for_claude();
}

static void plugins_are_told_with_what_is_wrong(void) {
    open_plugins_page();
    book_expect(&opened.book, "title Plugins of Claude Code | asked ");
    book_expect(&opened.book, "row pruning | orchard-tools | 1.4.0 | on | \n"
                              "row grafting | orchard-tools | 0.9.2 | on, with an error | Its hook names a program that is not there: "
                              "graft-check\n"
                              "row weather | meadow | 2.0.1 | off | \n"
                              "row weather | meadow | 2.0.1 | on, in this project | \n"
                              "row review |  |  | on, came with Claude Code | \n"
                              "heading On offer, 3\n"
                              "row beekeeping | orchard-tools | Keeps the hives in order | Keeps the hives in order\n");
    book_expect(&opened.book, "row Add a marketplace");
    book_expect_keys(&opened.book, "installed/user/pruning@orchard-tools", "enter details, f switch off, u update, d remove");
    book_expect_keys(&opened.book, "installed/user/weather@meadow", "enter details, o switch on, u update, d remove");
    book_expect_keys(&opened.book, "installed/user/review@builtin", "enter details, f switch off");
    book_expect_keys(&opened.book, "offered/cider@orchard-tools", "enter details, a add");
    end_book();
}

static void a_change_runs_beside_the_page_and_says_how_it_ended(void) {
    open_plugins_page();
    answer_claude("plugin-disable.hang", "");
    answer_claude("plugin-disable.out", "{\"outcome\": \"ok\"}\n");
    book_press(&opened.book, "installed/project/weather@meadow", "f");
    book_expect(&opened.book, "row weather | meadow | 2.0.1 | off | \n"
                              "row weather | meadow | 2.0.1 | switching off... | It goes on when you leave this page.\n");
    book_expect_keys(&opened.book, "installed/user/pruning@orchard-tools", "enter details");
    book_press(&opened.book, "installed/user/pruning@orchard-tools", "f");
    answer_claude("plugin-disable.go", "");
    wait_for_text("status weather is off. Sessions that are open go on as before until they are started anew.");
    expect_calls("plugin disable --json --scope project -- weather@meadow", 1);
    expect_calls("pruning@orchard-tools", 0);
    end_book();
}

static void a_change_that_fails_says_what_claude_code_says(void) {
    open_plugins_page();
    answer_claude("plugin-update.out", "{\"outcome\": \"error\", \"message\": \"the marketplace meadow cannot be reached\"}\n");
    answer_claude("plugin-update.code", "1");
    book_press(&opened.book, "installed/user/weather@meadow", "u");
    wait_for_text("status Not updated. Claude Code says: the marketplace meadow cannot be reached");
    end_book();
}

static void a_plugin_is_removed_after_a_yes_alone(void) {
    open_plugins_page();
    answer_claude("plugin-uninstall.out", "{\"outcome\": \"ok\"}\n");
    book_press(&opened.book, "installed/user/weather@meadow", "d");
    book_expect(&opened.book, "title Remove weather?");
    book_choose(&opened.book, "no");
    expect_calls("plugin uninstall", 0);
    book_press(&opened.book, "installed/user/weather@meadow", "d");
    book_choose(&opened.book, "yes");
    wait_for_text("status weather is removed.");
    expect_calls("plugin uninstall --json --scope user -- weather@meadow", 1);
    end_book();
}

#define WANTS_TO_RUN                                                                                                   \
    "{\"outcome\": \"error\", \"message\": \"a command\", \"shownCommand\": {\"pluginId\": \"cider@orchard-tools\", "      \
    "\"command\": \"npm install --global cider-press\", \"sha256\": \"5e1f\"}}\n"
#define CIDER_ROW "offered/cider@orchard-tools"

/** Has the marketplace of cider answer that it wants to run something first, and the user ask for what it is. */
static void ask_what_cider_wants_to_run(void) {
    book_press(&opened.book, CIDER_ROW, "a");
    wait_for_text("status Not installed. Its marketplace wants to run a command first. Press Enter on cider to see it.");
    book_choose(&opened.book, CIDER_ROW);
}

static void a_command_is_shown_by_enter_on_its_own_row_alone(void) {
    open_plugins_page();
    answer_claude("plugin-install.hang", "");
    answer_claude("plugin-install.out", WANTS_TO_RUN);
    book_press(&opened.book, CIDER_ROW, "a");
    book_expect(&opened.book, "row cider | adding...");
    answer_claude("plugin-install.go", "");
    wait_for_text("row cider | wants to run a command | Enter shows it. Nothing runs before you say yes.");
    check_text(book_page(&opened.book), CLAUDE_PLUGINS_PAGE, "the page the user works in");
    book_expect_keys(&opened.book, CIDER_ROW, "enter show the command, a add");
    book_choose(&opened.book, "offered/compost@meadow");
    book_expect(&opened.book, "title compost");
    book_escape(&opened.book);
    expect_calls("--accept-command", 0);
    book_choose(&opened.book, CIDER_ROW);
    book_expect(&opened.book, "title Run this?");
    book_escape(&opened.book);
    book_expect(&opened.book, "status Nothing was run, so nothing was changed.");
    expect_calls("--accept-command", 0);
    end_book();
}

static void the_spaces_of_a_command_are_counted(void) {
    open_plugins_page();
    answer_claude("plugin-install.out", "{\"outcome\": \"error\", \"shownCommand\": {\"pluginId\": \"cider@orchard-tools\", "
                                        "\"command\": \" rm 'a   b' c\", \"sha256\": \"5e1f\"}}\n");
    ask_what_cider_wants_to_run();
    book_expect(&opened.book, "text <1 space>rm 'a<3 spaces>b' c\n");
    end_book();
}

static void what_a_marketplace_wants_to_run_is_run_after_a_yes_to_it(void) {
    open_plugins_page();
    answer_claude("plugin-install.out", WANTS_TO_RUN);
    ask_what_cider_wants_to_run();
    book_expect(&opened.book, "title Run this?");
    book_expect(&opened.book, "To install cider, the marketplace orchard-tools wants to run:");
    book_expect(&opened.book, "text npm install --global cider-press\n");
    book_choose(&opened.book, "no");
    book_expect(&opened.book, "status Nothing was run, so nothing was changed.");
    expect_calls("--accept-command", 0);
    ask_what_cider_wants_to_run();
    answer_claude("plugin-install.out", "{\"outcome\": \"ok\"}\n");
    book_choose(&opened.book, "yes");
    wait_for_text("status cider is installed.");
    expect_calls("plugin install --json --accept-command 5e1f -- cider@orchard-tools", 1);
    end_book();
}

static void a_command_without_an_agreement_is_never_agreed_to(void) {
    open_plugins_page();
    answer_claude("plugin-install.out", "{\"outcome\": \"error\", \"shownCommand\": {\"pluginId\": \"cider@orchard-tools\", "
                                        "\"command\": \"make press\"}}\n");
    book_press(&opened.book, "offered/cider@orchard-tools", "a");
    wait_for_text("status Not installed. Its marketplace wants to run `make press`, which cannot be agreed to from here");
    check_text(book_page(&opened.book), CLAUDE_PLUGINS_PAGE, "no question that has no answer");
    end_book();
}

static void a_marketplace_is_added_by_what_was_typed(void) {
    open_plugins_page();
    answer_claude("plugin-marketplace-add.out", "{\"outcome\": \"ok\"}\n");
    book_choose(&opened.book, "marketplace");
    book_choose(&opened.book, "add");
    book_expect(&opened.book, "status Type where the marketplace is first.");
    book_fill(&opened.book, "address", "orchard/tools");
    book_choose(&opened.book, "add");
    wait_for_text("status orchard/tools is added.");
    expect_calls("plugin marketplace add --json -- orchard/tools", 1);
    end_book();
}

#define SECRET_ADDRESS "https://gardener:s3cret-pass@git.orchard.example/tools.git?key=s3cret-query#s3cret-part"

/** Adds the marketplace of SECRET_ADDRESS, which Claude Code answers with out, and expects said and nothing of its keys. */
static void expect_added_without_keys(const char *out, const char *code, const char *said) {
    open_plugins_page();
    answer_claude("plugin-marketplace-add.out", out);
    answer_claude("plugin-marketplace-add.code", code);
    book_choose(&opened.book, "marketplace");
    book_fill(&opened.book, "address", SECRET_ADDRESS);
    book_choose(&opened.book, "add");
    wait_for_text(said);
    book_expect_not(&opened.book, "s3cret");
    book_expect_not(&opened.book, "gardener");
    expect_calls("plugin marketplace add --json -- " SECRET_ADDRESS, 1);
    end_book();
    remove_scene_file(CLAUDE_ANSWERS, "plugin-marketplace-add.code");
}

/** What is said on stderr while the pages of the book are closed, freed. */
static char *said_at_the_end(void) {
    FILE *said = fopen(WHOLE_SCENE "/said", "wb");
    fflush(stderr);
    int before = COPY_HANDLE(HANDLE_OF(stderr));
    CHECK(said != NULL && before >= 0 && PUT_HANDLE(HANDLE_OF(said), HANDLE_OF(stderr)) >= 0);
    end_book();
    fflush(stderr);
    CHECK(PUT_HANDLE(before, HANDLE_OF(stderr)) >= 0);
    fclose(said);
    return read_scene_file(WHOLE_SCENE, "said");
}

/** Closes the pages while the marketplace of SECRET_ADDRESS is added, once Claude Code answered or, without out, before. */
static void expect_closed_without_keys(const char *out, const char *expected) {
    open_plugins_page();
    if (out == NULL) {
        answer_claude("plugin-marketplace-add.hang", "");
    } else {
        answer_claude("plugin-marketplace-add.out", out);
    }
    book_choose(&opened.book, "marketplace");
    book_fill(&opened.book, "address", SECRET_ADDRESS);
    book_choose(&opened.book, "add");
    if (out != NULL) {
        CHECK(claude_wait(opened.scene.pages->questions.askers[QUESTION_PLUGIN_CHANGE], 20000));
    }
    char *said = said_at_the_end();
    if (said == NULL || strstr(said, expected) == NULL || strstr(said, "s3cret") != NULL || strstr(said, "gardener") != NULL) {
        fprintf(stderr, "closed with `%s` and not with `%s`\n", said == NULL ? "nothing" : said, expected);
        check_failures++;
    }
    spisor_memory_release(said);
}

static void the_last_line_shows_no_key_of_an_address(void) {
    expect_closed_without_keys(NULL, "which is adding https://git.orchard.example/tools.git");
    expect_closed_without_keys("{\"outcome\": \"ok\"}\n", "https://git.orchard.example/tools.git is added.");
    expect_closed_without_keys("{\"outcome\": \"error\", \"message\": \"cannot clone " SECRET_ADDRESS "\"}\n",
                               "cannot clone https://git.orchard.example/tools.git");
}

static void the_address_of_a_marketplace_shows_no_key(void) {
    expect_added_without_keys("{\"outcome\": \"ok\"}\n", "0", "status https://git.orchard.example/tools.git is added.");
    expect_added_without_keys("{\"outcome\": \"error\", \"message\": \"cannot clone " SECRET_ADDRESS "\"}\n", "1",
                              "status Not added. Claude Code says: cannot clone https://git.orchard.example/tools.git\n");
    expect_added_without_keys("{\"outcome\": \"error\", \"message\": \"wrong password s3cret-pass\"}\n", "1",
                              "status Not added. What Claude Code says repeats a part of the address that is not shown, so it is left out.");
    expect_added_without_keys("fatal: " SECRET_ADDRESS " is no repository\n", "1", "status ");
}

static void a_plugin_tells_all_there_is_to_it(void) {
    open_plugins_page();
    book_choose(&opened.book, "installed/user/grafting@orchard-tools");
    book_expect(&opened.book, "title grafting | 0.9.2\n"
                              "text On, with an error.\n"
                              "text Its hook names a program that is not there: graft-check\n"
                              "text Grafts one plan onto another\n"
                              "text From the marketplace orchard-tools.\n"
                              "text Installed for you, in every folder.\n");
    end_book();
}

static void plugins_that_are_not_told_are_asked_for_again(void) {
    lay_out(NULL);
    answer_claude("plugin-list.code", "1");
    answer_claude("plugin-list.err", "the disk is full\n");
    answer_claude("plugin-list.out", "");
    open_at(CLAUDE_PLUGINS_PAGE);
    wait_for_claude();
    book_expect(&opened.book, "row no answer, r asks again | ");
    book_expect_not(&opened.book, "Add a marketplace");
    remove_scene_file(CLAUDE_ANSWERS, "plugin-list.code");
    remove_scene_file(CLAUDE_ANSWERS, "plugin-list.err");
    answer_claude("plugin-list.out", "{\"installed\": [], \"available\": []}\n");
    book_choose(&opened.book, "again");
    wait_for_text("text No plugin is installed, and no marketplace offers one.");
    end_book();
}

static void home_tells_how_a_change_ended_that_was_left(void) {
    lay_out(NULL);
    answer_claude("plugin-list.out", SOME_PLUGINS);
    answer_claude("plugin-update.hang", "");
    answer_claude("plugin-update.out", "{\"outcome\": \"ok\", \"updateOutcome\": \"up_to_date\"}\n");
    open_home();
    book_expect(&opened.book, "row Plugins | 4 on, 1 with an error\n");
    book_press(&opened.book, "start", "p");
    book_press(&opened.book, "installed/user/pruning@orchard-tools", "u");
    book_escape(&opened.book);
    check_text(book_page(&opened.book), HOME_PAGE, "the page seen");
    answer_claude("plugin-update.go", "");
    wait_for_text("status pruning is the newest already.");
    end_book();
}

static void a_change_is_waited_for_when_the_pages_close(void) {
    open_plugins_page();
    answer_claude("plugin-enable.out", "{\"outcome\": \"ok\"}\n");
    answer_claude("plugin-enable.hang", "");
    book_press(&opened.book, "installed/user/weather@meadow", "o");
    int64_t before = now_milliseconds();
    end_book();
    CHECK(now_milliseconds() - before < 20000);
}

/* The servers of Claude Code. */

static void open_servers_page(void) {
    lay_out(NULL);
    add_servers();
    answer_claude("mcp-list.out", CHECKED_SERVERS);
    open_at(SERVERS_PAGE);
    while (!page_questions_can_ask(&opened.scene.pages->questions)) {
        book_wait(&opened.book);
    }
}

static void check_servers(void) {
    book_press(&opened.book, "server/weather", "c");
    book_choose(&opened.book, "yes");
}

static void servers_are_told_from_the_files_and_started_by_nobody(void) {
    open_servers_page();
    book_expect(&opened.book, "title Servers | not checked\n");
    book_expect(&opened.book, "row weather | mcp.weather.example | by you | on | Whether it answers shows after a check. Its keys are "
                              "never shown.\n"
                              "row barn | npx | by you | on | ");
    book_expect(&opened.book, "row seeds | mcp.seeds.example | by the project | waits for approval | ");
    book_expect(&opened.book, "row Check all of them | Those of plugins and of your Claude account show once they are checked.\n");
    book_expect_keys(&opened.book, "server/weather", "enter details, l sign in");
    book_expect_keys(&opened.book, "server/barn", "enter details");
    book_expect_keys(&opened.book, "server/seeds", "enter details");
    book_choose(&opened.book, "server/barn");
    book_expect(&opened.book, "title barn\ntext On.\n");
    book_expect(&opened.book, "text Added by you.\ntext Program or address: npx\n");
    CHECK(strstr(opened.book.told, "secret") == NULL);
    expect_calls("mcp", 0);
    end_book();
}

static void a_check_starts_them_after_a_yes_alone(void) {
    open_servers_page();
    book_press(&opened.book, "server/weather", "c");
    book_expect(&opened.book, "title Check all of them?\ntext Claude Code starts every server that is on to see whether it answers. ");
    book_choose(&opened.book, "no");
    book_expect(&opened.book, "title Servers | not checked\n");
    expect_calls("mcp list", 0);
    check_servers();
    wait_for_text("title Servers | checked ");
    book_expect(&opened.book, "row weather | mcp.weather.example | by you | needs a sign-in | ");
    book_expect(&opened.book, "row barn | npx | by you | failed | It ended before it answered.\n");
    book_expect(&opened.book, "row seeds | mcp.seeds.example | by the project | waits for approval | ");
    book_expect(&opened.book, "row plugin:harvest:db |  | by a plugin | connected | ");
    book_expect(&opened.book, "row claude.ai Calendar |  | by your account | needs a sign-in | ");
    book_expect(&opened.book, "row Check again\n");
    book_expect_keys(&opened.book, "server/claude.ai Calendar", "enter details, l sign in");
    CHECK(strstr(opened.book.told, "secret") == NULL);
    end_book();
}

#define OTHER_SERVERS                                                                                                 \
    "{\"mcpServers\": {\"weather\": {\"type\": \"http\", \"url\": \"https://mcp.weather.example/other-path\"}, "              \
    "\"Calendar\": {\"command\": \"npx\"}}}"

static void what_a_check_says_counts_for_the_entry_that_was_checked_alone(void) {
    open_servers_page();
    check_servers();
    wait_for_text("title Servers | checked ");
    book_expect(&opened.book, "row weather | mcp.weather.example | by you | needs a sign-in | ");
    write_scene_file(USER_FOLDER, ".claude.json", OTHER_SERVERS);
    book_press(&opened.book, "server/weather", "r");
    book_expect(&opened.book, "row weather | mcp.weather.example | by you | on | ");
    book_expect(&opened.book, "row Calendar | npx | by you | on | ");
    book_expect_not(&opened.book, "row barn");
    book_expect(&opened.book, "row plugin:harvest:db |  | by a plugin | connected | ");
    end_book();
}

static void an_entry_that_changes_while_it_is_checked_is_not_told_as_checked(void) {
    open_servers_page();
    answer_claude("mcp-list.hang", "");
    check_servers();
    wait_for_text("title Servers | checking\n");
    write_scene_file(USER_FOLDER, ".claude.json", OTHER_SERVERS);
    answer_claude("mcp-list.go", "");
    wait_for_text("title Servers | checked ");
    book_expect(&opened.book, "row weather | mcp.weather.example | by you | on | ");
    end_book();
}

static void a_server_that_is_gone_says_so_on_its_own_page(void) {
    open_servers_page();
    book_choose(&opened.book, "server/barn");
    write_scene_file(USER_FOLDER, ".claude.json", OTHER_SERVERS);
    pages_read_again(opened.scene.pages);
    book_tell(&opened.book);
    check_text(book_page(&opened.book), SERVER_PAGE, "the page the user is on");
    book_expect(&opened.book, "text It is not there any more.");
    end_book();
}

static void leaving_the_page_stops_the_check(void) {
    open_servers_page();
    answer_claude("mcp-list.hang", "");
    check_servers();
    book_expect(&opened.book, "title Servers | checking\n");
    book_expect(&opened.book, "row weather | mcp.weather.example | by you | asking | Leaving this page stops the check.\n");
    book_expect(&opened.book, "row seeds | mcp.seeds.example | by the project | waits for approval | ");
    int64_t before = now_milliseconds();
    book_open(&opened.book, HOME_PAGE);
    book_escape(&opened.book);
    book_escape(&opened.book);
    CHECK(now_milliseconds() - before < 20000);
    CHECK(!are_servers_being_checked(opened.scene.pages));
    end_book();
}

static void a_check_that_fails_is_said_without_a_key(void) {
    open_servers_page();
    answer_claude("mcp-list.code", "1");
    answer_claude("mcp-list.err", "cannot start secret-argument\n");
    check_servers();
    wait_for_text("status The check failed: claude mcp list ended with 1.");
    book_expect(&opened.book, "title Servers | not checked\n");
    book_expect(&opened.book, "row weather | mcp.weather.example | by you | on | ");
    CHECK(strstr(opened.book.told, "secret") == NULL);
    end_book();
}

static void a_sign_in_takes_the_terminal_and_comes_back(void) {
    open_servers_page();
    book_press(&opened.book, "server/weather", "l");
    CHECK(opened.hand_over_count == 1 && opened.await_count == 0);
    expect_calls("mcp login -- weather", 1);
    book_expect(&opened.book, "status The sign-in to weather is over. A check says whether it answers now.");
    answer_claude("mcp-login.code", "1");
    book_press(&opened.book, "server/weather", "l");
    CHECK(opened.hand_over_count == 2 && opened.await_count == 1);
    book_expect(&opened.book, "status The sign-in to weather ended before it was done.");
    book_press(&opened.book, "server/barn", "l");
    CHECK(opened.hand_over_count == 2);
    end_book();
}

static void where_no_server_is_added_those_of_plugins_can_be_checked(void) {
    lay_out(NULL);
    open_at(SERVERS_PAGE);
    book_expect(&opened.book, "text You added no server, and this project brings none.\n");
    book_expect(&opened.book, "row Check those of plugins and of your Claude account | ");
    end_book();
}

static void a_file_of_servers_that_cannot_be_read_is_named(void) {
    lay_out(NULL);
    add_servers();
    write_scene_file(ORCHARD, ".mcp.json", "{\"mcpServers\": ");
    open_at(SERVERS_PAGE);
    book_expect(&opened.book, ".mcp.json cannot be read, so its servers are missing here.\n");
    book_expect(&opened.book, "row weather | ");
    end_book();
}

/** Expects what the pages would read of the state file called name to be told as unread, and nothing of it as none. */
static void expect_state_unread(const char *name) {
    static const char *const NONE[] = {"none added", "You added no server", "Claude login: none", "nobody"};
    static const char *const PAGES[] = {HOME_PAGE, SERVERS_PAGE, "auto-mode", MODELS_PAGE};
    stand_in.claude = NULL;
    open_at(HOME_PAGE);
    for (size_t page = 0; page < sizeof PAGES / sizeof *PAGES; page++) {
        book_open(&opened.book, PAGES[page]);
        for (size_t index = 0; index < sizeof NONE / sizeof *NONE; index++) {
            book_expect_not(&opened.book, NONE[index]);
        }
    }
    book_open(&opened.book, HOME_PAGE);
    book_expect(&opened.book, "Claude login: cannot be read.\n");
    book_expect(&opened.book, "row Servers | cannot be read\n");
    book_expect(&opened.book, "row Auto mode | not known\n");
    book_expect(&opened.book, "row Opus | not known | ");
    book_expect(&opened.book, "\nrow Settings | cannot be read | ");
    book_expect(&opened.book, name);
    book_open(&opened.book, SERVERS_PAGE);
    book_expect(&opened.book, " cannot be read, so its servers are missing here.\n");
    book_expect(&opened.book, name);
    book_open(&opened.book, "auto-mode");
    book_expect(&opened.book, "told Asked | not known\n");
    book_open(&opened.book, "settings");
    book_expect(&opened.book, name);
    book_expect(&opened.book, "row Model | ");
    end_book();
}

static void a_state_file_nobody_can_read_is_told_and_not_taken_for_none(void) {
    static const char *const FOLDERS[] = {USER_FOLDER, USER_FOLDER "/.claude"};
    static const char *const FILES[] = {".claude.json", ".config.json"};
    for (size_t index = 0; index < sizeof FILES / sizeof *FILES; index++) {
        held_file held;
        char path[2048];
        snprintf(path, sizeof path, "%s/%s", FOLDERS[index], FILES[index]);
        lay_out(NULL);
        write_scene_file(FOLDERS[index], FILES[index], SERVERS_OF_USER);
        if (hold_file(&held, path)) {
            expect_state_unread(FILES[index]);
        } else {
            open_at(HOME_PAGE);
            end_book();
        }
        let_go(&held);
        remove_scene_file(FOLDERS[index], FILES[index]);
    }
    lay_out(NULL);
    write_scene_file(FOLDERS[1], FILES[1], "{\"mcpServers\"");
    expect_state_unread(FILES[1]);
    remove_scene_file(FOLDERS[1], FILES[1]);
}

static void servers_that_are_known_stand_beside_those_that_are_not(void) {
    lay_out(NULL);
    add_servers();
    write_scene_file(USER_FOLDER, ".claude.json", "{\"mcpServers\": ");
    open_home();
    book_expect(&opened.book, "row Servers | 1 added, some cannot be read\n");
    end_book();
}

static void without_a_claude_code_nothing_is_checked(void) {
    lay_out(NULL);
    add_servers();
    stand_in.claude = NULL;
    open_at(SERVERS_PAGE);
    book_expect_keys(&opened.book, "server/weather", "enter details");
    book_choose(&opened.book, "check");
    check_text(book_page(&opened.book), SERVERS_PAGE, "the page seen");
    book_expect(&opened.book, "status Only Claude Code can check them, and it is not there, too old, or did not answer yet.");
    end_book();
}

static void home_tells_how_many_servers_wait(void) {
    lay_out(NULL);
    add_servers();
    open_home();
    book_expect(&opened.book, "row Servers | 3 added, 1 to approve\n");
    book_press(&opened.book, "start", "v");
    check_text(book_page(&opened.book), SERVERS_PAGE, "the page of the servers");
    end_book();
}

/* Auto mode. */

#define AUTO_PAGE "auto-mode"
#define ONE_STORED "{\"provider\":\"Plum\",\"model\":\"one\",\"name\":\"Stone One\"}"
#define TWO_STORED "{\"provider\":\"Plum\",\"model\":\"two\",\"name\":\"Stone Two\"}"
#define LOGIN_STORED "{\"ownLogin\":true}"
#define TO_ANTHROPIC "Parts of the conversation then go to Anthropic. If you do not, Claude Code may ask you each time instead."

static void open_auto_page(const char *stored) {
    lay_out(stored);
    sign_in(&opened.scene);
    open_at(AUTO_PAGE);
    wait_until("asking", 1);
}

static void auto_mode_tells_whom_it_asks_and_its_rules(void) {
    open_auto_page(MAP("\"opus\": [" ONE "]"));
    book_expect(&opened.book, "title Auto mode | asked ");
    book_expect(&opened.book, "text Before Claude Code does something by itself, it has a model check it.\n"
                              "told Asked | Stone One | answers for Sonnet\n"
                              "heading \nrow Give Sonnet to your Claude login | " TO_ANTHROPIC "\n");
    book_expect(&opened.book, "heading \nrow Transient Retry\nrow Security Discussion\n"
                              "heading \nrow Git Destructive\nrow Never prune in March\n"
                              "heading \nrow Exfil Scouting\n");
    book_expect_not(&opened.book, "Our farm");
    book_expect_not(&opened.book, "works");
    expect_calls("auto-mode config", 1);
    book_choose(&opened.book, "rule/softDeny/0");
    book_expect(&opened.book, "title Git Destructive\ntext Only when you asked for it.\ntext A force-push, or a branch taken away\n");
    book_escape(&opened.book);
    book_choose(&opened.book, "rule/softDeny/1");
    book_expect(&opened.book, "title A rule\ntext Only when you asked for it.\ntext Never prune in March\n");
    end_book();
}

static void sonnet_goes_to_the_login_after_a_yes_alone(void) {
    open_auto_page(MAP("\"opus\": [" ONE "]"));
    book_choose(&opened.book, "offer");
    book_expect(&opened.book, "title Give Sonnet to your Claude login?\ntext Your Claude login then answers whatever Claude Code asks "
                              "Sonnet, the check of auto mode too. Parts of the conversation then go to Anthropic.\n");
    book_choose(&opened.book, "no");
    expect_stored("{\"opus\":[" ONE_STORED "]}", "after a no");
    book_choose(&opened.book, "offer");
    book_choose(&opened.book, "yes");
    expect_stored("{\"opus\":[" ONE_STORED "],\"sonnet\":[" LOGIN_STORED "]}", "after a yes");
    book_expect(&opened.book, "title Auto mode | ");
    book_expect(&opened.book, "told Asked | your Claude login | answers for Sonnet\n");
    book_expect_not(&opened.book, "Give Sonnet");
    end_book();
}

static void a_sonnet_changed_meanwhile_is_not_given_away(void) {
    open_auto_page(MAP("\"opus\": [" ONE "]"));
    book_choose(&opened.book, "offer");
    set_settings(MAP("\"opus\": [" ONE "], \"sonnet\": [" TWO "]"));
    book_choose(&opened.book, "yes");
    expect_stored("{\"opus\":[" ONE_STORED "],\"sonnet\":[" TWO_STORED "]}", "what was chosen meanwhile");
    book_expect(&opened.book, "title Auto mode | ");
    book_expect(&opened.book, "status What you chose was changed from elsewhere meanwhile, so nothing was changed here.");
    book_expect(&opened.book, "told Asked | Stone Two | answers for Sonnet\n");
    end_book();
}

#define NOT_KNOWN_ASKED "told Asked | not known\n"
#define NAMES_WHOM(where, model)                                                                                       \
    "text CLAUDE_CODE_AUTO_MODE_MODEL in " where " names " model ". Claude Code asks that model, unless Anthropic or " \
    "your organization has it ask another. Who answers for it is not known here.\n"
#define NAMES_SONNET(where, model)                                                                                     \
    "text ANTHROPIC_DEFAULT_SONNET_MODEL in " where " names " model ". Claude Code asks that model where it can check, " \
    "and else its own Sonnet. Which of them answers is not known here.\n"

/** Expects the page of auto mode to say told where the environment sets variable to value. */
static void expect_asked_with(const char *variable, const char *value, const char *told) {
    lay_out(NULL);
    sign_in(&opened.scene);
    set_scene_variable(&opened.scene, variable, value);
    open_at(AUTO_PAGE);
    book_expect(&opened.book, told);
    end_book();
}

static void a_variable_that_names_the_model_of_the_check_is_told(void) {
    static const char LOGIN_ASKED[] = "told Asked | your Claude login | answers for Sonnet\n";
    expect_asked_with("CLAUDE_CODE_AUTO_MODE_MODEL", "pear-9", NOT_KNOWN_ASKED NAMES_WHOM("your environment", "pear-9"));
    expect_asked_with("ANTHROPIC_DEFAULT_SONNET_MODEL", "pear-9", NOT_KNOWN_ASKED NAMES_SONNET("your environment", "pear-9"));
    expect_asked_with("CLAUDE_CODE_AUTO_MODE_MODEL", "", LOGIN_ASKED);
    expect_asked_with("CLAUDE_CODE_AUTO_MODE_MODEL", "claude-sonnet-4-6", LOGIN_ASKED);
    expect_asked_with("ANTHROPIC_DEFAULT_SONNET_MODEL", "sonnet", LOGIN_ASKED);
    expect_asked_with("CLAUDE_CODE_AUTO_MODE_MODEL", "claude-opus-4-6", NOT_KNOWN_ASKED);
}

static void the_variable_that_wins_is_told_with_its_file(void) {
    lay_out(MAP("\"opus\": [" ONE "]"));
    sign_in(&opened.scene);
    set_scene_variable(&opened.scene, "ANTHROPIC_DEFAULT_SONNET_MODEL", "quince-2");
    set_scene_variable(&opened.scene, "CLAUDE_CODE_AUTO_MODE_MODEL", "plum-1");
    write_scene_file(USER_FOLDER "/.claude", "settings.json", "{\"env\": {\"CLAUDE_CODE_AUTO_MODE_MODEL\": \"pear-9\"}}");
    open_at(AUTO_PAGE);
    book_expect(&opened.book, NOT_KNOWN_ASKED NAMES_WHOM("~" SLASH ".claude" SLASH "settings.json", "pear-9"));
    book_expect_not(&opened.book, "Give Sonnet");
    book_expect_not(&opened.book, "quince-2");
    book_expect_not(&opened.book, "plum-1");
    book_open(&opened.book, HOME_PAGE);
    book_expect(&opened.book, "row Auto mode | a variable names whom\n");
    end_book();
    lay_out(MAP("\"sonnet\": [" ONE "]"));
    set_scene_variable(&opened.scene, "ANTHROPIC_DEFAULT_SONNET_MODEL", "quince-2");
    set_scene_variable(&opened.scene, "CLAUDE_CODE_AUTO_MODE_MODEL", "claude-sonnet-4-6");
    open_at(AUTO_PAGE);
    book_expect(&opened.book, "told Asked | Stone One | answers for Sonnet\n");
    end_book();
}

static void where_nobody_can_be_asked_the_models_are_offered(void) {
    lay_out(NULL);
    open_at(AUTO_PAGE);
    book_expect(&opened.book, "told Asked | nobody\n"
                              "heading \nrow Choose who answers for Sonnet | Nobody answers for Sonnet, so nobody can check.\n");
    book_choose(&opened.book, "choose");
    book_expect(&opened.book, "title Models\n");
    check_text(opened.stand, "slot/sonnet", "where the cursor stands");
    end_book();
}

static void whom_it_asks_stands_while_the_rules_are_asked_or_fail(void) {
    lay_out(NULL);
    sign_in(&opened.scene);
    answer_claude("auto-mode-config.hang", "");
    open_at(AUTO_PAGE);
    wait_for_text("title Auto mode | asking");
    book_expect(&opened.book, "told Asked | your Claude login | answers for Sonnet\n");
    book_expect(&opened.book, "told The rules | asking\n");
    end_book();
    lay_out(NULL);
    sign_in(&opened.scene);
    answer_claude("auto-mode-config.code", "1");
    answer_claude("auto-mode-config.err", "the disk is full\n");
    answer_claude("auto-mode-config.out", "");
    open_at(AUTO_PAGE);
    wait_for_text("row The rules | no answer, r asks again | ");
    book_expect(&opened.book, "the disk is full");
    book_expect(&opened.book, "told Asked | your Claude login | answers for Sonnet\n");
    remove_scene_file(CLAUDE_ANSWERS, "auto-mode-config.code");
    remove_scene_file(CLAUDE_ANSWERS, "auto-mode-config.err");
    answer_claude("auto-mode-config.out", SOME_RULES);
    book_press(&opened.book, "rules", "r");
    wait_for_text("row Transient Retry\n");
    end_book();
}

static void what_was_chosen_and_cannot_be_read_is_nobody_s_answer(void) {
    lay_out(UNREADABLE);
    open_at(AUTO_PAGE);
    book_expect(&opened.book, "text Whom it asks is not known, since what you chose cannot be read. ");
    book_expect_not(&opened.book, "told Asked");
    book_expect_not(&opened.book, "Give Sonnet");
    book_open(&opened.book, HOME_PAGE);
    book_expect(&opened.book, "row Auto mode | not known\n");
    end_book();
}

/* Settings. */

#define USERS_FILE "~" SLASH ".claude" SLASH "settings.json"
#define NEXT_SESSION "It counts for the next session. Open ones stay as they are."
#define NOT_HERE "What you choose is written to your file, but does not count here, as said below."
#define OPUS_AND_PLAN "{\n  \"theirs\": {\"kept\": [1.0]},\n  \"model\": \"opus\",\n  \"permissions\": {\"defaultMode\": \"plan\", \"deny\": [\"Read(x)\"]}\n}\n"

static void set_users_settings(const char *text) {
    write_scene_file(SETTINGS_FOLDER_OF(USER_FOLDER), "settings.json", text);
}

static void expect_users_settings(const char *expected, const char *label) {
    char *text = read_scene_file(SETTINGS_FOLDER_OF(USER_FOLDER), "settings.json");
    check_text(text == NULL ? "no file" : text, expected, label);
    spisor_memory_release(text);
}

static void open_settings_page(const char *text) {
    lay_out(NULL);
    if (text != NULL) {
        set_users_settings(text);
    }
    open_at(SETTINGS_PAGE);
}

static void settings_tells_what_a_session_starts_with(void) {
    open_settings_page(OPUS_AND_PLAN);
    book_expect(&opened.book, "title Settings\n"
                              "row Model | Opus | " NEXT_SESSION "\n"
                              "row Mode | Plan | " NEXT_SESSION "\n"
                              "heading \n"
                              "text They stand in " USERS_FILE ", for every folder. A project's own settings may say otherwise.\n");
    book_expect_keys(&opened.book, "model", "enter choose, d let Claude Code decide");
    end_book();
    open_settings_page(NULL);
    book_expect(&opened.book, "row Model | Claude Code decides | " NEXT_SESSION "\nrow Mode | Claude Code decides | " NEXT_SESSION "\n");
    book_expect_keys(&opened.book, "mode", "enter choose");
    end_book();
}

static void a_choice_is_written_and_nothing_beside_it(void) {
    open_settings_page(OPUS_AND_PLAN);
    book_choose(&opened.book, "mode");
    book_expect(&opened.book, "title Mode | now Plan\n"
                              "row Claude Code decides\nrow Manual\nrow Accept edits\nrow Plan\n"
                              "row Auto | a model checks instead | The page Auto mode says which model, and by which rules.\n"
                              "row Don't ask\nrow Bypass permissions | it asks for nothing\n");
    check_text(opened.stand, "value/plan", "the cursor stands on what holds");
    book_choose(&opened.book, "value/acceptEdits");
    expect_users_settings("{\n  \"theirs\": {\"kept\": [1.0]},\n  \"model\": \"opus\",\n"
                          "  \"permissions\": {\"defaultMode\": \"acceptEdits\", \"deny\": [\"Read(x)\"]}\n}\n",
                          "a mode chosen");
    book_expect(&opened.book, "title Settings\nrow Model | Opus | " NEXT_SESSION "\nrow Mode | Accept edits | ");
    book_press(&opened.book, "mode", "d");
    book_expect(&opened.book, "row Mode | Claude Code decides | ");
    book_choose(&opened.book, "model");
    book_choose(&opened.book, "value/sonnet");
    book_expect(&opened.book, "row Model | Sonnet | ");
    book_expect_not(&opened.book, "status ");
    char *text = read_scene_file(SETTINGS_FOLDER_OF(USER_FOLDER), "settings.json");
    CHECK(text != NULL && strstr(text, "\"theirs\": {\"kept\": [1.0]}") != NULL && strstr(text, "\"deny\": [\"Read(x)\"]") != NULL &&
          strstr(text, "defaultMode") == NULL && strstr(text, "\"model\": \"sonnet\"") != NULL);
    spisor_memory_release(text);
    end_book();
}

static void a_model_we_have_no_name_for_is_shown_and_kept(void) {
    open_settings_page("{\"model\": \"claude-elm-9\"}");
    book_expect(&opened.book, "row Model | claude-elm-9 | ");
    book_choose(&opened.book, "model");
    book_expect(&opened.book, "title Model | now claude-elm-9\nrow claude-elm-9\nrow Claude Code decides\nrow Default\n");
    check_text(opened.stand, "own", "the cursor stands on it");
    book_choose(&opened.book, "own");
    expect_users_settings("{\"model\": \"claude-elm-9\"}", "chosen again");
    book_expect(&opened.book, "title Settings\n");
    end_book();
}

static void a_mode_that_asks_for_nothing_is_asked_about_first(void) {
    open_settings_page(OPUS_AND_PLAN);
    book_choose(&opened.book, "mode");
    book_choose(&opened.book, "value/bypassPermissions");
    expect_users_settings(OPUS_AND_PLAN, "before the answer");
    book_expect(&opened.book, "title Bypass permissions?\ntext Claude Code then asks for nothing at all before it does something, "
                              "in every session that starts with your settings.\n");
    book_choose(&opened.book, "no");
    expect_users_settings(OPUS_AND_PLAN, "after a no");
    book_choose(&opened.book, "value/bypassPermissions");
    book_choose(&opened.book, "yes");
    char *text = read_scene_file(SETTINGS_FOLDER_OF(USER_FOLDER), "settings.json");
    CHECK(text != NULL && strstr(text, "\"defaultMode\": \"bypassPermissions\"") != NULL);
    spisor_memory_release(text);
    book_expect(&opened.book, "title Settings\nrow Model | Opus | " NEXT_SESSION "\nrow Mode | Bypass permissions | ");
    end_book();
}

static void a_file_changed_meanwhile_is_read_again(void) {
    static const char THEIRS[] = "{\"model\": \"haiku\"}";
    open_settings_page(OPUS_AND_PLAN);
    book_choose(&opened.book, "model");
    set_users_settings(THEIRS);
    book_choose(&opened.book, "value/sonnet");
    expect_users_settings(THEIRS, "what another program wrote");
    book_expect(&opened.book, "title Settings\nrow Model | Haiku | ");
    book_expect(&opened.book, "status Not changed: by now the file says something else. Choose again.");
    set_users_settings(OPUS_AND_PLAN);
    book_press(&opened.book, "model", "d");
    expect_users_settings(OPUS_AND_PLAN, "what was not shown yet");
    end_book();
}

static void settings_that_cannot_be_read_are_not_written(void) {
    static const char BROKEN[] = "{ no json";
    static const char FOREIGN[] = "{\"model\": {\"id\": \"opus\"}}";
    open_settings_page(BROKEN);
    book_expect(&opened.book, "settings.json");
    book_expect(&opened.book, "row Read it again | Nothing is changed while it is so.\n");
    book_expect_not(&opened.book, "row Model");
    book_open(&opened.book, HOME_PAGE);
    book_expect(&opened.book, "\nrow Settings | cannot be read | ");
    book_expect_not(&opened.book, "row Auto mode | asks your Claude login\nrow Settings");
    book_choose(&opened.book, "settings");
    set_users_settings(FOREIGN);
    book_choose(&opened.book, "again");
    book_expect(&opened.book, "holds something else than text under model");
    book_expect_not(&opened.book, "row Model");
    set_users_settings(OPUS_AND_PLAN);
    book_choose(&opened.book, "again");
    book_choose(&opened.book, "model");
    set_users_settings(BROKEN);
    book_choose(&opened.book, "value/sonnet");
    expect_users_settings(BROKEN, "broken while it was chosen");
    book_expect(&opened.book, "title Settings\n");
    book_expect(&opened.book, "row Read it again");
    end_book();
}

/** Expects the row right below Start and Continue to be expected: settings, or nothing before the gap. */
static void expect_beneath_start(const char *expected, const char *label) {
    const char *start = strstr(opened.book.sheet, "row Start | ");
    const char *gap = start == NULL ? NULL : strstr(start, "\nheading ");
    const char *row = start == NULL ? NULL : strstr(start, "\nrow Settings | ");
    const char *proceed = start == NULL ? NULL : strstr(start, "\nrow Continue | ");
    int is_beneath = row != NULL && gap != NULL && row < gap && proceed != NULL && strchr(proceed + 1, '\n') == row;
    CHECK(gap != NULL);
    check_text(is_beneath ? "settings" : "nothing", expected, label);
}

static void settings_stand_beneath_the_starts_only_while_a_file_cannot_be_read(void) {
    static const char *const PLACES[] = {USER_FOLDER "/.claude", ORCHARD "/.claude"};
    for (size_t index = 0; index < sizeof PLACES / sizeof *PLACES; index++) {
        lay_out(NULL);
        sign_in(&opened.scene);
        write_scene_file(PLACES[index], "settings.json", "{ no json");
        open_home();
        expect_beneath_start("settings", PLACES[index]);
        book_expect(&opened.book, "row Auto mode | asks your Claude login\nrow Providers | ");
        check_text(opened.keys, "mspvaltiogr", "the keys of a page that starts nothing");
        write_scene_file(PLACES[index], "settings.json", "{}");
        book_press(&opened.book, "start", "r");
        expect_beneath_start("nothing", "once it can be read");
        book_expect(&opened.book, "row Auto mode | asks your Claude login\nrow Settings | ");
        end_book();
        remove_scene_file(PLACES[index], "settings.json");
    }
}

static void what_overrules_the_file_is_named(void) {
    lay_out(NULL);
    set_users_settings(OPUS_AND_PLAN);
    set_projects_settings("{\"model\": \"haiku\", \"permissions\": {\"defaultMode\": \"bypassPermissions\"}}");
    open_at(SETTINGS_PAGE);
    book_expect(&opened.book, "row Model | Opus | " NOT_HERE "\nrow Mode | Plan | " NEXT_SESSION "\n");
    book_expect(&opened.book, "text The model of a session here is Haiku: " PROJECTS_FILE " says so.\n");
    book_expect_not(&opened.book, "The mode of");
    book_open(&opened.book, HOME_PAGE);
    book_expect(&opened.book, "row Start | with Haiku, in plan mode\n");
    book_expect(&opened.book, "row Settings | 1 overruled here\n");
    end_book();
    lay_out(NULL);
    set_users_settings(OPUS_AND_PLAN);
    set_projects_settings("{}");
    write_scene_file(WHOLE_SCENE "/managed", "managed-settings.json", "{\"permissions\": {\"defaultMode\": \"dontAsk\"}}");
    opened.scene.session.managed.folder = WHOLE_SCENE "/managed";
    set_scene_variable(&opened.scene, "ANTHROPIC_MODEL", "fable");
    open_at(SETTINGS_PAGE);
    book_expect(&opened.book, "text The model of a session here is Fable: ANTHROPIC_MODEL in your environment says so.\n"
                              "text The mode of a session here is Don't ask: your organization's settings say so.\n");
    end_book();
    lay_out(NULL);
    set_users_settings("{\"permissions\": {\"defaultMode\": \"auto\"}}");
    set_projects_settings("{\"permissions\": {\"disableAutoMode\": \"disable\"}}");
    open_at(SETTINGS_PAGE);
    book_expect(&opened.book, "text No session here starts in the mode Auto: " PROJECTS_FILE " switches it off.\n");
    book_open(&opened.book, HOME_PAGE);
    book_expect(&opened.book, "row Start | a new session in this folder\n");
    end_book();
    remove_scene_file(SETTINGS_FOLDER_OF(ORCHARD), "settings.json");
}

static void what_does_not_count_in_cc_is_told_with_where_it_stands(void) {
    lay_out(NULL);
    set_projects_settings("{\"env\": {\"HTTPS_PROXY\": \"http://of-the-user.example\"}}");
    open_at(SETTINGS_PAGE);
    book_expect(&opened.book, "heading \nrow HTTPS_PROXY | " PROJECTS_FILE " | no proxy | "
                              "In " PROJECTS_FILE ". Nothing there is changed: it counts when you start claude itself.\n");
    book_expect_not(&opened.book, "of-the-user");
    book_open(&opened.book, HOME_PAGE);
    book_expect(&opened.book, "row Settings | 1 does not count in cc\n");
    end_book();
    remove_scene_file(SETTINGS_FOLDER_OF(ORCHARD), "settings.json");
}

/* Models. */

static void models_tells_every_place_and_how_it_stands(void) {
    lay_out(MAP("\"opus\": [" ONE ", " LOGIN "], \"haiku\": [" GRAIN ", " LOGIN "]"));
    sign_in(&opened.scene);
    open_at(MODELS_PAGE);
    book_expect(&opened.book, "row Opus |  | Stone One answers | An open window follows");
    book_expect(&opened.book, "row  1 Stone One | Plum | there | ");
    book_expect(&opened.book, "row  2 Claude login |  | behind it | ");
    book_expect(&opened.book, "row Haiku |  | Claude login answers | Grain is not there any more, so your Claude login answers, which you put "
                              "behind it.\nrow  1 Grain | Quince | not there any more | ");
    book_expect(&opened.book, "row  2 Claude login |  | there | ");
    book_expect(&opened.book, "told  nothing chosen\n");
    book_expect(&opened.book, "row Sonnet |  | Stone One answers | In auto mode Claude Code has Sonnet check");
    book_expect_keys(&opened.book, "slot/opus", "enter choose, b one behind it, l Claude login, d take out");
    book_expect_keys(&opened.book, "place/opus/0", "enter choose, l Claude login, d take out");
    book_expect_keys(&opened.book, "place/opus/1", "enter choose, b one behind it, d take out");
    book_expect_keys(&opened.book, "slot/sonnet", "enter choose, l Claude login");
    end_book();
}

static void a_picked_model_goes_where_it_was_asked_for(void) {
    lay_out(NULL);
    sign_in(&opened.scene);
    stand_in.picked_provider = "Plum", stand_in.picked_model = "two", stand_in.picked_name = "Stone Two";
    open_at(MODELS_PAGE);
    book_expect_not(&opened.book, "nothing chosen\n");
    book_choose(&opened.book, "slot/opus");
    book_expect(&opened.book, "title forebay/pick/opus\n");
    book_choose(&opened.book, "picked");
    book_expect(&opened.book, "title Models\n");
    book_expect(&opened.book, "row  1 Stone Two | Plum | there | ");
    expect_stored("{\"opus\":[{\"provider\":\"Plum\",\"model\":\"two\",\"name\":\"Stone Two\"}]}", "chosen");
    stand_in.picked_provider = "Quince", stand_in.picked_model = "pome", stand_in.picked_name = "Pome";
    book_press(&opened.book, "slot/opus", "b");
    book_choose(&opened.book, "picked");
    book_expect(&opened.book, "row  2 Pome | Quince | behind it | ");
    book_press(&opened.book, "place/opus/1", "l");
    book_expect(&opened.book, "row  2 Claude login |  | behind it | ");
    end_book();
}

static void a_model_is_taken_out_after_a_question_where_that_changes_who_answers(void) {
    lay_out(MAP("\"opus\": [" ONE ", " LOGIN "]"));
    sign_in(&opened.scene);
    open_at(MODELS_PAGE);
    book_press(&opened.book, "place/opus/1", "d");
    book_expect(&opened.book, "title Models\n");
    book_expect_not(&opened.book, "2 Claude login");
    book_press(&opened.book, "slot/opus", "d");
    book_expect(&opened.book, "title Take Stone One out?\ntext No model is chosen then, so your Claude login answers.\n"
                              "heading \nrow No, leave it\nrow Yes, take it out\n");
    book_choose(&opened.book, "no");
    book_expect(&opened.book, "row  1 Stone One | Plum | there | ");
    book_press(&opened.book, "place/opus/0", "d");
    book_choose(&opened.book, "yes");
    book_expect(&opened.book, "title Models\n");
    book_expect(&opened.book, "Nothing is chosen, so your Claude login answers each of them.");
    expect_stored("{}", "taken out");
    end_book();
}

static void a_choice_changed_from_elsewhere_is_shown_and_not_written_over(void) {
    lay_out(MAP("\"opus\": [" ONE "]"));
    sign_in(&opened.scene);
    open_at(MODELS_PAGE);
    set_settings(MAP("\"opus\": [" TWO "]"));
    book_press(&opened.book, "slot/opus", "l");
    book_expect(&opened.book, "status What you chose was changed from elsewhere meanwhile, so nothing was changed here.");
    book_expect(&opened.book, "row  1 Stone Two | Plum | there | ");
    book_press(&opened.book, "slot/opus", "l");
    book_expect(&opened.book, "row  1 Claude login |  | there | ");
    book_expect_not(&opened.book, "status ");
    end_book();
}

static void a_choice_that_cannot_be_read_is_said_and_read_again(void) {
    lay_out(UNREADABLE);
    open_at(MODELS_PAGE);
    book_expect(&opened.book, "text What you chose cannot be read. ");
    book_expect(&opened.book, "row Read it again | Nothing is changed while it is so.\n");
    set_settings(MAP("\"opus\": [" ONE "]"));
    book_choose(&opened.book, "again");
    book_expect(&opened.book, "row  1 Stone One | Plum | there | ");
    end_book();
}

/** The chosen models are lost with the file, so none is said not to have been chosen. */
static void a_choice_that_is_in_doubt_is_not_said_to_be_none(void) {
    lay_out("{ broken");
    open_home();
    book_expect(&opened.book, "row Opus | nobody | what you chose cannot be read | ");
    book_expect_not(&opened.book, "Nothing is chosen");
    book_expect_not(&opened.book, "nobody answers yet");
    book_choose(&opened.book, "slot/opus");
    book_expect_not(&opened.book, "Nothing is chosen");
    book_press(&opened.book, "slot/opus", "l");
    book_expect(&opened.book, "status ");
    CHECK(opened.book.status_role == TERMINAL_ROLE_DANGER_TEXT);
    end_book();
}

/* What Claude Code signs in with. */

static void expect_no_claude_login(void) {
    book_expect_not(&opened.book, ". Claude login: ");
    book_expect_not(&opened.book, "your Claude login");
    book_expect_not(&opened.book, "| Claude login |");
    book_expect_not(&opened.book, "Sign in to Claude");
    book_expect_not(&opened.book, "sign in anew");
}

static void a_helper_the_folder_names_is_no_claude_login(void) {
    lay_out_login(NULL, HELPER_SETTINGS, LOGIN_BY("api_key_helper"));
    open_home();
    book_expect(&opened.book, INSTEAD "a key from a helper" BY_THIS_FOLDER);
    book_expect(&opened.book, "row Opus | key of a helper |  | Nothing is chosen, so the key of a helper answers each of them.\n");
    book_expect(&opened.book, "row Auto mode | asks the key of a helper\n");
    expect_no_claude_login();
    book_choose(&opened.book, "start");
    expect_started("[]", "a start with the key of a helper");
    end_login();
}

static void the_other_pages_name_the_key_of_a_helper_too(void) {
    lay_out_login(MAP("\"opus\": [" ONE ", " LOGIN "], \"haiku\": [" GRAIN ", " LOGIN "]"), HELPER_SETTINGS, LOGIN_BY("api_key_helper"));
    open_home();
    book_choose(&opened.book, "slot/opus");
    book_expect(&opened.book, "row  2 key of a helper |  | behind it | ");
    book_expect(&opened.book, "row Haiku |  | key of a helper answers | Grain is not there any more, so the key of a helper answers, which you put");
    book_expect(&opened.book, "You can give Sonnet to the key of a helper: parts of the conversation then go to Anthropic.");
    book_expect_keys(&opened.book, "slot/sonnet", "enter choose, l key of a helper");
    expect_no_claude_login();
    book_open(&opened.book, AUTO_PAGE);
    wait_until("asking", 1);
    book_expect(&opened.book, "row Give Sonnet to the key of a helper | " TO_ANTHROPIC "\n");
    book_choose(&opened.book, "offer");
    book_expect(&opened.book, "title Give Sonnet to the key of a helper?\ntext The key of a helper then answers whatever Claude Code asks Sonnet");
    expect_no_claude_login();
    end_login();
}

static void a_key_is_told_with_who_sets_it(void) {
    lay_out_login(NULL, NULL, LOGIN_BY("api_key"));
    set_scene_variable(&opened.scene, "ANTHROPIC_API_KEY", "an-invented-key");
    open_home();
    book_expect(&opened.book, INSTEAD "an API key, set by your environment.\n");
    book_expect(&opened.book, "row Opus | API key |  | Nothing is chosen, so the API key answers each of them.\n");
    book_expect_not(&opened.book, "an-invented-key");
    expect_no_claude_login();
    end_login();
    lay_out_login(NULL, NULL, LOGIN_BY("api_key"));
    set_users_settings("{\"env\": {\"ANTHROPIC_API_KEY\": \"an-invented-key\"}}");
    open_home();
    book_expect(&opened.book, INSTEAD "an API key, set by ~" SLASH ".claude" SLASH "settings.json.\n");
    end_login();
    lay_out_login(NULL, NULL, LOGIN_BY("api_key"));
    write_scene_file(USER_FOLDER, ".claude.json", "{\"primaryApiKey\": \"an-invented-key\"}");
    open_home();
    book_expect(&opened.book, INSTEAD "an API key, which Claude Code keeps.\n");
    end_login();
}

/** @implNote Claude Code 2.1.358 leaves what the folder's settings set out of what it says of its login, and starts with it all the same. */
static void what_the_folder_sets_is_told_whatever_claude_says(void) {
    static const struct {
        const char *projects;
        const char *said;
        const char *row;
    } CASES[] = {{"{\"env\": {\"ANTHROPIC_AUTH_TOKEN\": \"an-invented-token\"}}", INSTEAD "a token" BY_THIS_FOLDER,
                  "row Opus | token |  | Nothing is chosen, so the token answers each of them.\n"},
                 {"{\"env\": {\"ANTHROPIC_API_KEY\": \"an-invented-key\"}}", INSTEAD "an API key" BY_THIS_FOLDER,
                  "row Opus | API key |  | Nothing is chosen, so the API key answers each of them.\n"}};
    static const char *const ANSWERS[] = {SIGNED_IN, SIGNED_OUT};
    for (size_t index = 0; index < 4; index++) {
        lay_out_login(NULL, CASES[index / 2].projects, ANSWERS[index % 2]);
        open_home();
        book_expect(&opened.book, CASES[index / 2].said);
        book_expect(&opened.book, CASES[index / 2].row);
        book_expect_not(&opened.book, "nobody");
        expect_no_claude_login();
        end_login();
    }
}

/** @implNote Claude Code 2.1.358 says "Not logged in" with that alone, and sends its own login where there is one. */
static void a_login_token_of_the_folder_is_nobodys(void) {
    const char *projects = "{\"env\": {\"CLAUDE_CODE_OAUTH_TOKEN\": \"an-invented-token\"}}";
    lay_out_login(NULL, projects, SIGNED_OUT);
    open_home();
    book_expect(&opened.book, "Claude login: none.\nrow Sign in to Claude | nobody answers yet | ");
    book_expect(&opened.book, "row Opus | nobody |");
    end_login();
    lay_out_login(NULL, projects, SIGNED_IN);
    keep_tokens();
    open_home();
    book_expect(&opened.book, "text ~/orchard on main. Claude login: there, until Jan 14 at the latest.\n");
    book_expect(&opened.book, "row Opus | Claude login |");
    end_login();
}

static void a_token_of_the_user_is_told_apart_from_a_claude_login(void) {
    lay_out_login(NULL, NULL, LOGIN_BY("oauth_token"));
    set_scene_variable(&opened.scene, "ANTHROPIC_AUTH_TOKEN", "an-invented-token");
    open_home();
    book_expect(&opened.book, INSTEAD "a token, set by your environment.\n");
    expect_no_claude_login();
    end_login();
    lay_out_login(NULL, NULL, LOGIN_BY("oauth_token"));
    open_home();
    book_expect(&opened.book, "Signed in by a way cc does not know: oauth_token");
    end_login();
}

static void a_key_claude_keeps_is_told_as_the_one_it_says(void) {
    lay_out_login(NULL, NULL, "{\"loggedIn\": true, \"authMethod\": \"api_key\", \"apiKeySource\": \"/login managed key\"}");
    write_scene_file(USER_FOLDER, ".claude.json", "{\"primaryApiKey\": \"an-invented-key\"}");
    set_scene_variable(&opened.scene, "ANTHROPIC_API_KEY", "an-invented-key");
    open_home();
    book_expect(&opened.book, INSTEAD "an API key, which Claude Code keeps.\n");
    end_login();
}

static void tokens_without_an_account_are_a_login(void) {
    lay_out_login(NULL, NULL, SIGNED_IN);
    keep_tokens();
    open_home();
    book_expect(&opened.book, "Claude login: there, until Jan 14 at the latest.\n");
    book_expect(&opened.book, "row Opus | Claude login |");
    end_login();
}

/** One that ended and cannot be renewed: Claude Code tells of it all the same, and a start is handed the front door's token. */
static void a_login_a_start_does_not_go_by_is_told_as_that(void) {
    lay_out_login(NULL, NULL, SIGNED_IN);
    keep_login("{\"claudeAiOauth\": {\"accessToken\": \"invented\", \"expiresAt\": 1, \"scopes\": [\"user:inference\"]}}");
    open_home();
    book_expect(&opened.book, "Claude login: there, until Jan 14 at the latest, but cc starts without it.\n");
    book_expect(&opened.book, "row Opus | nobody |");
    end_login();
}

/** The order was measured with Claude Code 2.1.358. */
static void the_files_tell_who_pays_in_the_order_claude_goes_by(void) {
    static const struct {
        const char *projects;
        const char *state;
        int has_tokens;
        const char *said;
    } CASES[] = {{"{\"apiKeyHelper\": \"no-such-helper\", \"env\": {\"ANTHROPIC_AUTH_TOKEN\": \"an-invented-token\"}}", "{}", 0, INSTEAD "a token"},
                 {"{\"apiKeyHelper\": \"no-such-helper\", \"env\": {\"ANTHROPIC_API_KEY\": \"an-invented-key\"}}", "{}", 0,
                  INSTEAD "a key from a helper"},
                 {"{\"env\": {\"ANTHROPIC_API_KEY\": \"an-invented-key\"}}", "{}", 1, INSTEAD "an API key" BY_THIS_FOLDER},
                 {"{}", "{\"primaryApiKey\": \"an-invented-key\"}", 1, "text ~/orchard on main. Claude login: there.\n"},
                 {"{}", "{\"primaryApiKey\": \"an-invented-key\"}", 0, INSTEAD "an API key, which Claude Code keeps.\n"}};
    for (size_t index = 0; index < sizeof CASES / sizeof *CASES; index++) {
        lay_out_login(NULL, CASES[index].projects, SIGNED_IN);
        write_scene_file(USER_FOLDER, ".claude.json", CASES[index].state);
        if (CASES[index].has_tokens) {
            keep_tokens();
        }
        answer_claude("version.out", "2.1.310 (Claude Code)\n");
        open_home();
        book_expect(&opened.book, CASES[index].said);
        end_login();
    }
}

static void a_key_goes_before_a_login_token(void) {
    lay_out_login(NULL, NULL, SIGNED_IN);
    answer_claude("version.out", "2.1.310 (Claude Code)\n");
    set_scene_variable(&opened.scene, "ANTHROPIC_API_KEY", "an-invented-key");
    set_scene_variable(&opened.scene, "CLAUDE_CODE_OAUTH_TOKEN", "an-invented-token");
    open_home();
    book_expect(&opened.book, INSTEAD "an API key, set by your environment.\n");
    end_login();
}

static void another_provider_is_named_and_answers_nothing_here(void) {
    lay_out_login(NULL, BEDROCK_SETTINGS, BY_BEDROCK);
    sign_in(&opened.scene);
    open_home();
    book_expect(&opened.book, INSTEAD "Amazon Bedrock" BY_THIS_FOLDER);
    book_expect(&opened.book, "row Opus | nobody |  | Claude Code asks Amazon Bedrock here, past cc, so nobody answers.\n");
    book_expect(&opened.book, "row Auto mode | nobody to ask\n");
    book_expect_not(&opened.book, "nobody answers yet");
    book_expect(&opened.book, "row Start | not possible with your settings | ");
    book_expect(&opened.book, "CLAUDE_CODE_USE_BEDROCK");
    expect_no_claude_login();
    book_choose(&opened.book, "start");
    expect_started("nothing", "a start past the front door");
    end_login();
    lay_out_login(NULL, NULL, "{\"loggedIn\": true, \"authMethod\": \"third_party\", \"apiProvider\": \"pear\\u001bcloud\"}");
    open_home();
    book_expect(&opened.book, INSTEAD "another provider, pear");
    book_expect_not(&opened.book, "\x1b");
    expect_no_claude_login();
    end_login();
}

static void a_method_nobody_knows_is_told_as_itself(void) {
    lay_out_login(NULL, NULL, LOGIN_BY("pear_sign_in"));
    sign_in(&opened.scene);
    open_home();
    book_expect(&opened.book, "text ~/orchard on main. Signed in by a way cc does not know: pear_sign_in.\n");
    book_expect(&opened.book, "row Opus | pear_sign_in |  | Nothing is chosen, so pear_sign_in answers each of them.\n");
    expect_no_claude_login();
    end_login();
    lay_out_login(NULL, NULL, "{\"loggedIn\": true}");
    open_home();
    book_expect(&opened.book, "text ~/orchard on main. Signed in, but Claude Code does not say how.\n");
    expect_no_claude_login();
    end_login();
}

static void what_claude_says_goes_before_what_the_files_know(void) {
    lay_out_login(NULL, HELPER_SETTINGS, SIGNED_IN);
    open_home();
    book_expect(&opened.book, "Claude login: there, until Jan 14 at the latest.\n");
    book_expect(&opened.book, "row Opus | Claude login |");
    answer_claude("auth-status.out", LOGIN_BY("api_key_helper"));
    book_press(&opened.book, "start", "r");
    wait_for_text(INSTEAD "a key from a helper" BY_THIS_FOLDER);
    book_expect(&opened.book, "row Opus | key of a helper |");
    end_login();
    lay_out_login(NULL, NULL, SIGNED_OUT);
    sign_in(&opened.scene);
    open_home();
    book_expect(&opened.book, "Claude login: none.\nrow Sign in to Claude | nobody answers yet | ");
    book_expect(&opened.book, "row Opus | nobody |");
    end_login();
}

static void where_claude_is_not_asked_the_files_tell_how(void) {
    static const struct {
        const char *projects;
        const char *said;
    } CASES[] = {{HELPER_SETTINGS, INSTEAD "a key from a helper" BY_THIS_FOLDER},
                 {BEDROCK_SETTINGS, INSTEAD "Amazon Bedrock" BY_THIS_FOLDER},
                 {"{\"env\": {\"ANTHROPIC_API_KEY\": \"an-invented-key\"}}", INSTEAD "an API key" BY_THIS_FOLDER},
                 {"{\"env\": {\"ANTHROPIC_AUTH_TOKEN\": \"an-invented-token\"}}", INSTEAD "a token" BY_THIS_FOLDER},
                 {"{}", "text ~/orchard on main. Claude login: none.\n"}};
    for (size_t index = 0; index < sizeof CASES / sizeof *CASES; index++) {
        lay_out_login(NULL, CASES[index].projects, SIGNED_IN);
        answer_claude("version.out", "2.1.310 (Claude Code)\n");
        open_home();
        book_expect(&opened.book, CASES[index].said);
        end_login();
    }
}

int main(void) {
    cJSON *declared = declare_defaults();
    home_tells_the_week_only_while_a_claude_login_pays();
    home_tells_the_week_once_it_is_known();
    limits_tells_whose_words_the_numbers_are();
    limits_tells_the_window_and_the_model_that_came();
    no_number_an_unreadable_one_and_a_strange_one_are_three_sentences();
    looking_at_the_limits_again_asks_nobody();
    home_tells_what_the_files_know();
    with_nothing_chosen_the_login_answers_each();
    where_nobody_answers_a_provider_is_offered_first();
    start_and_continue_end_the_pages_with_their_words();
    a_start_the_settings_forbid_is_told_before_it();
    in_a_folder_that_is_gone_the_pages_stand();
    what_cannot_be_read_does_not_end_the_pages();
    providers_that_are_asked_yet_are_told_as_such();
    a_row_leads_to_its_page_and_back();
    signing_in_hands_the_terminal_over_and_asks_anew();
    a_sign_in_that_fails_leaves_its_words_and_is_said();
    where_the_terminal_is_not_handed_over_nothing_is_started();
    a_login_without_an_end_is_told_without_one();
    a_claude_that_hangs_leaves_the_page_usable();
    a_question_that_fails_is_said_and_asked_again();
    a_missing_claude_is_offered_once_and_noticed_when_it_comes();
    a_search_that_is_refused_is_not_taken_for_none();
    claude_is_installed_after_a_yes_alone();
    an_installed_claude_the_loader_cannot_be_entered_in_is_said();
    a_command_that_cannot_be_started_is_said();
    a_claude_that_is_too_old_is_updated_after_a_yes();
    sessions_are_told_by_where_they_are();
    a_damaged_record_is_not_taken_for_none();
    enter_says_where_an_open_one_is_and_starts_nothing();
    one_in_the_background_comes_here_and_the_page_asks_anew();
    an_earlier_one_goes_on_in_its_own_folder();
    where_the_open_ones_are_not_known_that_is_said();
    the_earlier_ones_stand_while_the_open_ones_are_asked();
    where_there_is_none_a_new_one_is_offered();
    the_page_can_show_this_folder_alone();
    a_record_that_cannot_be_read_is_said();
    sessions_no_key_can_name_are_told_alone();
    home_tells_which_sessions_wait_and_leads_to_them();
    moments_are_told_as_people_say_them();
    plugins_are_told_with_what_is_wrong();
    a_change_runs_beside_the_page_and_says_how_it_ended();
    a_change_that_fails_says_what_claude_code_says();
    a_plugin_is_removed_after_a_yes_alone();
    what_a_marketplace_wants_to_run_is_run_after_a_yes_to_it();
    a_command_is_shown_by_enter_on_its_own_row_alone();
    the_spaces_of_a_command_are_counted();
    the_address_of_a_marketplace_shows_no_key();
    the_last_line_shows_no_key_of_an_address();
    a_command_without_an_agreement_is_never_agreed_to();
    a_marketplace_is_added_by_what_was_typed();
    a_plugin_tells_all_there_is_to_it();
    plugins_that_are_not_told_are_asked_for_again();
    home_tells_how_a_change_ended_that_was_left();
    a_change_is_waited_for_when_the_pages_close();
    servers_are_told_from_the_files_and_started_by_nobody();
    a_check_starts_them_after_a_yes_alone();
    what_a_check_says_counts_for_the_entry_that_was_checked_alone();
    an_entry_that_changes_while_it_is_checked_is_not_told_as_checked();
    a_server_that_is_gone_says_so_on_its_own_page();
    leaving_the_page_stops_the_check();
    a_check_that_fails_is_said_without_a_key();
    a_sign_in_takes_the_terminal_and_comes_back();
    where_no_server_is_added_those_of_plugins_can_be_checked();
    a_file_of_servers_that_cannot_be_read_is_named();
    a_state_file_nobody_can_read_is_told_and_not_taken_for_none();
    servers_that_are_known_stand_beside_those_that_are_not();
    without_a_claude_code_nothing_is_checked();
    home_tells_how_many_servers_wait();
    auto_mode_tells_whom_it_asks_and_its_rules();
    sonnet_goes_to_the_login_after_a_yes_alone();
    a_sonnet_changed_meanwhile_is_not_given_away();
    a_variable_that_names_the_model_of_the_check_is_told();
    the_variable_that_wins_is_told_with_its_file();
    where_nobody_can_be_asked_the_models_are_offered();
    whom_it_asks_stands_while_the_rules_are_asked_or_fail();
    what_was_chosen_and_cannot_be_read_is_nobody_s_answer();
    settings_tells_what_a_session_starts_with();
    a_choice_is_written_and_nothing_beside_it();
    a_model_we_have_no_name_for_is_shown_and_kept();
    a_mode_that_asks_for_nothing_is_asked_about_first();
    a_file_changed_meanwhile_is_read_again();
    settings_that_cannot_be_read_are_not_written();
    settings_stand_beneath_the_starts_only_while_a_file_cannot_be_read();
    what_overrules_the_file_is_named();
    what_does_not_count_in_cc_is_told_with_where_it_stands();
    models_tells_every_place_and_how_it_stands();
    a_picked_model_goes_where_it_was_asked_for();
    a_model_is_taken_out_after_a_question_where_that_changes_who_answers();
    a_choice_changed_from_elsewhere_is_shown_and_not_written_over();
    a_choice_that_cannot_be_read_is_said_and_read_again();
    a_helper_the_folder_names_is_no_claude_login();
    the_other_pages_name_the_key_of_a_helper_too();
    a_key_is_told_with_who_sets_it();
    what_the_folder_sets_is_told_whatever_claude_says();
    a_login_token_of_the_folder_is_nobodys();
    tokens_without_an_account_are_a_login();
    a_token_of_the_user_is_told_apart_from_a_claude_login();
    a_key_claude_keeps_is_told_as_the_one_it_says();
    a_login_a_start_does_not_go_by_is_told_as_that();
    the_files_tell_who_pays_in_the_order_claude_goes_by();
    a_key_goes_before_a_login_token();
    another_provider_is_named_and_answers_nothing_here();
    a_method_nobody_knows_is_told_as_itself();
    what_claude_says_goes_before_what_the_files_know();
    where_claude_is_not_asked_the_files_tell_how();
    a_choice_that_is_in_doubt_is_not_said_to_be_none();
    spisor_value_release(&defaults);
    cJSON_Delete(declared);
    return check_summary("pages_test");
}
