#include "pages/server_rows.h"

#include <stdio.h>
#include <string.h>

#include "said.h"
#include "server_sign_in.h"
#include "text.h"

#define SERVER_ROW "server/"
#define OF_A_PLUGIN "plugin:"
#define ASKED_STATE "asking"

typedef struct state_words {
    const char *state;
    const char *said;
    uint32_t role;
    const char *about;
} state_words;

static const state_words STATES[] = {
    {"on", "on", TERMINAL_ROLE_TEXT, "Whether it answers shows after a check. Its keys are never shown."},
    {ASKED_STATE, "asking", TERMINAL_ROLE_TEXT_MUTED, "Leaving this page stops the check."},
    {"connected", "connected", TERMINAL_ROLE_SUCCESS_TEXT, "It answered."},
    {"needs-sign-in", "needs a sign-in", TERMINAL_ROLE_WARNING_TEXT, "It answers once you are signed in to it."},
    {"failed", "failed", TERMINAL_ROLE_DANGER_TEXT, "Why is not known. Claude Code says more with `claude mcp list`."},
    {"blocked", "blocked", TERMINAL_ROLE_WARNING_TEXT, "Claude Code says it is blocked, so it does not start it."},
    {"waits-for-approval", "waits for approval", TERMINAL_ROLE_WARNING_TEXT,
     "It came with this project. Claude Code asks you about it when it starts here."},
    {"disabled", "off", TERMINAL_ROLE_TEXT_MUTED, "It is switched off for this project, so Claude Code does not start it."},
    {"rejected", "rejected", TERMINAL_ROLE_TEXT_MUTED, "It was rejected, so Claude Code does not start it."},
    {"not-checked", "not checked", TERMINAL_ROLE_TEXT_MUTED, "Claude Code left it out of the check."}};

static const state_words UNKNOWN = {"not-known", "not known", TERMINAL_ROLE_WARNING_TEXT, "How it stands cannot be told."};

static const state_words *words_of(const cJSON *server) {
    const char *state = json_text(server, "state");
    for (size_t index = 0; state != NULL && index < sizeof STATES / sizeof *STATES; index++) {
        if (strcmp(STATES[index].state, state) == 0) {
            return &STATES[index];
        }
    }
    return &UNKNOWN;
}

static int is_in_state(const cJSON *server, const char *state) {
    return words_of(server)->state == state || strcmp(words_of(server)->state, state) == 0;
}

int are_servers_checked(const claude_pages *pages) {
    return pages->questions.known[QUESTION_SERVER_CHECK].state == SPISOR_PROGRAM_ANSWERED;
}

int are_servers_being_checked(const claude_pages *pages) {
    return pages->questions.known[QUESTION_SERVER_CHECK].state == SPISOR_PROGRAM_ASKING;
}

/* The servers there are. */

static const char *added_in(const cJSON *server) {
    static const char *const SAID[][2] = {{"user", "by you"}, {"local", "by you, here"}, {"project", "by the project"}};
    const char *scope = json_text(server, "scope");
    for (size_t index = 0; scope != NULL && index < sizeof SAID / sizeof *SAID; index++) {
        if (strcmp(SAID[index][0], scope) == 0) {
            return SAID[index][1];
        }
    }
    return "not known by whom";
}

int remember_checked_servers(claude_pages *pages) {
    const cJSON *now = pages->facts.server_entries;
    cJSON *entries = now == NULL ? cJSON_CreateArray() : cJSON_Duplicate(now, 1);
    cJSON_Delete(pages->checked_entries);
    pages->checked_entries = entries;
    return entries != NULL;
}

/** Whether the server called id is still the very one the last check began with. */
static int is_checked_one(const claude_pages *pages, const char *id) {
    const cJSON *then = item_called(pages->checked_entries, "id", id);
    return then != NULL && cJSON_Compare(then, item_called(pages->facts.server_entries, "id", id), 1);
}

/** Shows a server of the files as the check says it is, or as asked while one runs; 0 when memory runs out. */
static int add_of_files(const claude_pages *pages, cJSON *shown, const cJSON *read, const cJSON *checked) {
    cJSON *server = cJSON_Duplicate(read, 1);
    int is_it = is_checked_one(pages, json_text(read, "id"));
    const cJSON *now = is_it ? item_called(checked, "id", json_text(read, "id")) : NULL;
    const char *state = now != NULL                                                                ? json_text(now, "state")
                        : is_it && are_servers_being_checked(pages) && is_in_state(read, "on") ? ASKED_STATE
                                                                                                   : json_text(read, "state");
    cJSON_DeleteItemFromObjectCaseSensitive(server, "state");
    int is_whole = server != NULL && cJSON_AddStringToObject(server, "added", added_in(read)) != NULL &&
                   add_optional_text(server, "state", state) && add_optional_text(server, "why", json_text(now, "why"));
    return add_list_item(shown, whole_or_nothing(server, is_whole));
}

/** Adds whether a server no file names can be signed in to, asked only where it needs that; 0 when memory runs out. */
static int add_sign_in(const claude_pages *pages, cJSON *server) {
    cJSON *refusal = NULL;
    int is_needed = is_in_state(server, "needs-sign-in") && pages->facts.binary != NULL;
    cJSON *command = is_needed ? server_sign_in(pages->facts.binary, pages->place->session->environment, json_text(server, "id"), &refusal)
                               : NULL;
    int is_whole = (!is_needed || command != NULL || refusal != NULL) &&
                   cJSON_AddBoolToObject(server, "canSignIn", command != NULL) != NULL;
    cJSON_Delete(command);
    return add_new_item(server, "signInRefusal", refusal == NULL ? cJSON_CreateNull() : refusal) && is_whole;
}

static int add_of_check(const claude_pages *pages, cJSON *shown, const cJSON *checked) {
    cJSON *server = cJSON_Duplicate(checked, 1);
    int is_of_plugin = strncmp(json_text(checked, "id"), OF_A_PLUGIN, strlen(OF_A_PLUGIN)) == 0;
    int is_whole = server != NULL && cJSON_AddStringToObject(server, "added", is_of_plugin ? "by a plugin" : "by your account") != NULL &&
                   cJSON_AddStringToObject(server, "address", "") != NULL && add_sign_in(pages, server);
    return add_list_item(shown, whole_or_nothing(server, is_whole));
}

cJSON *shown_servers(const claude_pages *pages) {
    const cJSON *read = member(pages->facts.servers, "servers");
    const cJSON *checked = pages->questions.known[QUESTION_SERVER_CHECK].value;
    cJSON *shown = cJSON_CreateArray();
    int is_whole = shown != NULL;
    const cJSON *server;
    cJSON_ArrayForEach(server, read) {
        is_whole = is_whole && add_of_files(pages, shown, server, checked);
    }
    cJSON_ArrayForEach(server, checked) {
        const char *id = json_text(server, "id");
        int is_of_files = item_called(read, "id", id) != NULL || item_called(pages->checked_entries, "id", id) != NULL;
        is_whole = is_whole && (is_of_files || add_of_check(pages, shown, server));
    }
    return whole_or_nothing(shown, is_whole);
}

/* Their rows. */

const char *server_row(page_texts *texts, const cJSON *server) {
    return is_first_called(server, "id") ? page_text_joined(texts, SERVER_ROW, json_text(server, "id"), NULL) : NULL;
}

const cJSON *server_of_row(const cJSON *servers, const char *row) {
    size_t length = strlen(SERVER_ROW);
    return row != NULL && strncmp(row, SERVER_ROW, length) == 0 ? item_called(servers, "id", row + length) : NULL;
}

terminal_cell server_standing(const cJSON *server) {
    const state_words *words = words_of(server);
    return (terminal_cell){words->said, words->role};
}

const char *server_about(page_texts *texts, const cJSON *server) {
    const char *why = json_text(server, "why");
    const cJSON *refusal = member(server, "signInRefusal");
    if (is_in_state(server, "needs-sign-in") && cJSON_IsObject(refusal)) {
        return page_text_joined(texts, "No sign-in from here: ", page_text_begun_small(texts, page_text_of_refusal(texts, refusal)), NULL);
    }
    return why == NULL ? words_of(server)->about : page_text_joined(texts, page_text_begun_large(texts, why), ".", NULL);
}

terminal_cell servers_said(const claude_pages *pages, page_texts *texts) {
    char added[32];
    char waiting[64] = "";
    int waiting_count = 0;
    const cJSON *server;
    const cJSON *servers = member(pages->facts.servers, "servers");
    int count = cJSON_GetArraySize(servers);
    int is_part_unread = cJSON_GetArraySize(member(pages->facts.servers, "unreadable")) > 0;
    if (servers == NULL || (count == 0 && is_part_unread)) {
        return (terminal_cell){"cannot be read", TERMINAL_ROLE_WARNING_TEXT};
    }
    cJSON_ArrayForEach(server, servers) {
        waiting_count += is_in_state(server, "waits-for-approval");
    }
    snprintf(added, sizeof added, count == 0 ? "none added" : "%d added", count);
    if (is_part_unread) {
        return (terminal_cell){page_text_joined(texts, added, ", some cannot be read", NULL), TERMINAL_ROLE_WARNING_TEXT};
    }
    if (waiting_count > 0) {
        snprintf(waiting, sizeof waiting, ", %d to approve", waiting_count);
    }
    return (terminal_cell){page_text_joined(texts, added, waiting, NULL), waiting_count > 0 ? TERMINAL_ROLE_WARNING_TEXT : TERMINAL_ROLE_TEXT};
}
