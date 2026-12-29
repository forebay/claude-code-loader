#include "pages/own.h"

#include <string.h>

#include "claude.h"
#include "pages/ago.h"
#include "pages/paint.h"
#include "pages/programs.h"
#include "pages/question.h"
#include "pages/server_rows.h"
#include "server_sign_in.h"
#include "spisor/allocation.h"
#include "spisor/definition.h"
#include "text.h"

#define CHECK_ROW "check"
#define CHECK_KEY "c"
#define SIGN_IN_KEY "l"
#define AGAIN_KEY "r"

/** Whether a sign-in to server is possible and may be of use. */
static int is_sign_in_offered(const claude_pages *pages, const cJSON *server) {
    static const char *const STATES[] = {"on", "needs-sign-in", "failed"};
    const char *state = json_text(server, "state");
    int is_of_use = 0;
    for (size_t index = 0; state != NULL && index < sizeof STATES / sizeof *STATES; index++) {
        is_of_use |= strcmp(STATES[index], state) == 0;
    }
    return is_of_use && pages->facts.binary != NULL && cJSON_IsTrue(member(server, "canSignIn"));
}

static const char *checked_said(const claude_pages *pages, page_texts *texts) {
    char time[MOMENT_SIZE];
    if (!are_servers_checked(pages)) {
        return are_servers_being_checked(pages) ? "checking" : "not checked";
    }
    time_said(time, pages->questions.known[QUESTION_SERVER_CHECK].answered_at);
    return page_text_joined(texts, "checked ", time, NULL);
}

/** Says of which files the servers are missing, and why those of the project stand as not known. */
static void tell_unreadable(const claude_pages *pages, page_texts *texts) {
    const cJSON *file;
    const cJSON *refusal = pages->facts.servers == NULL ? pages->facts.servers_refusal : member(pages->facts.servers, "refusal");
    cJSON_ArrayForEach(file, member(pages->facts.servers, "unreadable")) {
        const char *path = page_text_taken(texts, shortened_path(pages->place->session->environment, file->valuestring));
        pages->writer->text(pages->writer->context,
                            page_text_joined(texts, page_text_visible(texts, path), " cannot be read, so its servers are missing here.", NULL),
                            TERMINAL_ROLE_WARNING_TEXT);
    }
    if (cJSON_IsObject(refusal)) {
        pages->writer->text(pages->writer->context, page_text_of_refusal(texts, refusal), TERMINAL_ROLE_WARNING_TEXT);
    }
}

static void tell_server(const claude_pages *pages, page_texts *texts, const cJSON *server) {
    int can_sign_in = is_sign_in_offered(pages, server);
    paint_row(pages->writer, &(page_row){.id = server_row(texts, server),
                                         .label = json_text(server, "name"),
                                         .cells = {{json_text(server, "address"), TERMINAL_ROLE_TEXT_MUTED},
                                                   {json_text(server, "added"), TERMINAL_ROLE_TEXT_MUTED},
                                                   server_standing(server)},
                                         .about = server_about(texts, server),
                                         .keys = {{PAGE_ENTER, "details"}, {can_sign_in ? SIGN_IN_KEY : NULL, "sign in"}}});
}

static void tell_check(const claude_pages *pages, int has_servers) {
    const char *label = are_servers_checked(pages) ? "Check again"
                        : has_servers              ? "Check all of them"
                                                   : "Check those of plugins and of your Claude account";
    paint_gap(pages->writer);
    paint_plain_columns(pages->writer);
    if (are_servers_being_checked(pages)) {
        paint_row(pages->writer, &(page_row){.label = "Leaving this page stops the check."});
        return;
    }
    paint_row(pages->writer, &(page_row){.id = CHECK_ROW,
                                         .label = label,
                                         .about = are_servers_checked(pages)
                                                      ? NULL
                                                      : "Those of plugins and of your Claude account show once they are checked.",
                                         .keys = {{PAGE_ENTER, "check"}}});
}

/** Says beneath the page why there is no check. */
static void tell_failure(const claude_pages *pages, page_texts *texts) {
    const spisor_program_answer *known = &pages->questions.known[QUESTION_SERVER_CHECK];
    if (known->state == SPISOR_PROGRAM_ASKING_FAILED) {
        const char *why = page_text_begun_small(texts, page_text_of_refusal(texts, known->refusal));
        pages->writer->status(pages->writer->context, page_text_joined(texts, "The check failed: ", why, NULL), TERMINAL_ROLE_DANGER_TEXT);
    }
}

static void tell(claude_pages *pages, page_texts *texts) {
    static const page_column COLUMNS[] = {{"Server", 0}, {"Program or address", 2}, {"Added", 1}, {"How it stands", 0}};
    const terminal_writer *writer = pages->writer;
    cJSON *servers = shown_servers(pages);
    const cJSON *server;
    texts->has_failed |= servers == NULL;
    writer->title(writer->context, "Servers", checked_said(pages, texts));
    tell_unreadable(pages, texts);
    if (cJSON_GetArraySize(servers) > 0) {
        paint_columns(writer, COLUMNS, 4);
        writer->search(writer->context, "servers");
    } else if (pages->facts.servers != NULL && cJSON_GetArraySize(member(pages->facts.servers, "unreadable")) == 0) {
        writer->text(writer->context, "You added no server, and this project brings none.", TERMINAL_ROLE_TEXT_MUTED);
    }
    cJSON_ArrayForEach(server, servers) {
        tell_server(pages, texts, server);
    }
    tell_check(pages, cJSON_GetArraySize(servers) > 0);
    if (!are_servers_being_checked(pages)) {
        writer->key(writer->context, CHECK_KEY, are_servers_checked(pages) ? "check again" : "check all");
    }
    writer->key(writer->context, AGAIN_KEY, "read again");
    tell_failure(pages, texts);
    cJSON_Delete(servers);
}

/* The keys. */

static void ask_for_check(claude_pages *pages) {
    if (are_servers_being_checked(pages)) {
        return;
    }
    if (!page_questions_can_ask(&pages->questions)) {
        pages_set_news(pages, SERVERS_PAGE, "Only " CLAUDE_LABEL " can check them, and it is not there, too old, or did not answer yet.",
                       TERMINAL_ROLE_WARNING_TEXT);
        return;
    }
    pages->writer->go(pages->writer->context, CHECK_SERVERS_PAGE);
}

/** Has Claude Code sign in to server in this terminal; whether it answers then is left to a check. 0 when memory runs out. */
static int sign_in(claude_pages *pages, page_texts *texts, const cJSON *server) {
    int exit_code = 0;
    cJSON *refusal = NULL;
    const cJSON *environment = pages->place->session->environment;
    cJSON *command = server_sign_in(pages->facts.binary, environment, json_text(server, "id"), &refusal);
    int has_run = command != NULL && pages_run_command(pages, texts, SERVERS_PAGE, command, &exit_code);
    if (command == NULL) {
        pages_set_refusal(pages, texts, SERVERS_PAGE, refusal);
    } else if (has_run && exit_code != 0) {
        pages_await_key(pages);
        pages_set_news(pages, SERVERS_PAGE,
                       page_text_joined(texts, "The sign-in to ", json_text(server, "name"), " ended before it was done.", NULL),
                       TERMINAL_ROLE_WARNING_TEXT);
    } else if (has_run) {
        pages_set_news(pages, SERVERS_PAGE,
                       page_text_joined(texts, "The sign-in to ", json_text(server, "name"), " is over. A check says whether it answers now.",
                                        NULL),
                       TERMINAL_ROLE_TEXT);
        pages_read_again(pages);
    }
    int is_known = command != NULL || refusal != NULL;
    cJSON_Delete(command);
    cJSON_Delete(refusal);
    return is_known;
}

static int show_server(claude_pages *pages, const char *row) {
    spisor_memory_release(pages->shown_server);
    pages->shown_server = spisor_memory_duplicate_text(row);
    pages->writer->go(pages->writer->context, SERVER_PAGE);
    return pages->shown_server != NULL;
}

static int choose_server(claude_pages *pages, page_texts *texts, const char *row, const char *key) {
    cJSON *servers = shown_servers(pages);
    const cJSON *server = server_of_row(servers, row);
    int is_done = servers != NULL;
    if (server != NULL && strcmp(key, PAGE_ENTER) == 0) {
        is_done = show_server(pages, row);
    } else if (server != NULL && strcmp(key, SIGN_IN_KEY) == 0 && is_sign_in_offered(pages, server)) {
        is_done = sign_in(pages, texts, server);
    }
    cJSON_Delete(servers);
    return is_done;
}

static int chosen(claude_pages *pages, page_texts *texts, const char *row, const char *key) {
    if (strcmp(key, AGAIN_KEY) == 0) {
        pages_read_again(pages);
    } else if (strcmp(key, CHECK_KEY) == 0 || strcmp(row, CHECK_ROW) == 0) {
        ask_for_check(pages);
    } else {
        return choose_server(pages, texts, row, key);
    }
    return 1;
}

static void stop_check(claude_pages *pages) {
    page_questions_leave(&pages->questions, QUESTION_SERVER_CHECK);
}

const own_page OWN_SERVERS_PAGE = {SERVERS_PAGE, ASKS(QUESTION_VERSION) | ASKS(QUESTION_SERVER_CHECK), tell, chosen, NULL, stop_check};

/* One server. */

static void tell_one(claude_pages *pages, page_texts *texts) {
    cJSON *servers = shown_servers(pages);
    const cJSON *server = server_of_row(servers, pages->shown_server);
    const terminal_writer *writer = pages->writer;
    texts->has_failed |= servers == NULL;
    if (server == NULL) {
        paint_gone(writer, "Server", "It is not there any more.");
        cJSON_Delete(servers);
        return;
    }
    const char *address = json_text(server, "address");
    terminal_cell standing = server_standing(server);
    writer->title(writer->context, json_text(server, "name"), "");
    writer->text(writer->context, page_text_joined(texts, page_text_begun_large(texts, standing.text), ".", NULL), standing.role);
    writer->text(writer->context, server_about(texts, server), TERMINAL_ROLE_TEXT);
    writer->text(writer->context, page_text_joined(texts, "Added ", json_text(server, "added"), ".", NULL), TERMINAL_ROLE_TEXT_MUTED);
    if (address != NULL && address[0] != '\0') {
        writer->text(writer->context, page_text_joined(texts, "Program or address: ", address, NULL), TERMINAL_ROLE_TEXT_MUTED);
    }
    cJSON_Delete(servers);
}

static int choose_nothing(claude_pages *pages, page_texts *texts, const char *row, const char *key) {
    (void)pages, (void)texts, (void)row, (void)key;
    return 1;
}

const own_page OWN_SERVER_PAGE = {SERVER_PAGE, ASKS(QUESTION_VERSION), tell_one, choose_nothing, NULL, NULL};

/* The question before a check. */

static void tell_question(claude_pages *pages, page_texts *texts) {
    runtime_pages_question question = SPISOR_INIT(runtime_pages_question);
    question.title = "Check all of them?";
    question.question = CLAUDE_LABEL " starts every server that is on to see whether it answers. "
                                     "Their programs run on this computer for that.";
    page_ask(pages, texts, &question, "check them");
}

static int answer_question(claude_pages *pages, page_texts *texts, const char *row, const char *key) {
    uint32_t reply = page_reply(pages, row, key);
    (void)texts;
    if (reply == RUNTIME_PAGES_ANSWER_YES) {
        pages_read_again(pages);
        page_questions_ask_again(&pages->questions, ASKS(QUESTION_SERVER_CHECK));
    }
    if (reply != RUNTIME_PAGES_ANSWER_NONE) {
        pages->writer->back(pages->writer->context);
    }
    return 1;
}

const own_page OWN_CHECK_SERVERS_PAGE = {CHECK_SERVERS_PAGE, ASKS(QUESTION_VERSION), tell_question, answer_question, NULL, NULL};
