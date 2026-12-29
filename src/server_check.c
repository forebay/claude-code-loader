#include <stdio.h>
#include <string.h>

#include "cli/refusal.h"
#include "said.h"
#include "servers.h"
#include "text.h"
#include "visible_text.h"

/** Claude Code gives each server 30 s, and asks several at once. */
#define CHECK_MILLISECONDS 180000
#define STATE_MARK " - "

/** Text of Claude Code's and what this loader says for it. */
typedef struct said_as {
    const char *theirs;
    const char *ours;
} said_as;

/** Behind the ` - ` that ends where a server is, and the sign before some of them. */
static const said_as STATES[] = {{"Connected", "connected"},
                                 {"Needs authentication", "needs-sign-in"},
                                 {"Failed to connect", "failed"},
                                 {"Connection error", "failed"},
                                 {"Blocked", "blocked"},
                                 {"Pending approval", "waits-for-approval"},
                                 {"Disabled", "disabled"},
                                 {"Rejected", "rejected"},
                                 {"Not checked", "not-checked"}};

static const said_as FAULTS[] = {{"timed out", "it did not answer in time"},
                                 {"ETIMEDOUT", "it did not answer in time"},
                                 {"ECONNREFUSED", "nothing answers at its address"},
                                 {"ENOTFOUND", "its address is not known"},
                                 {"ECONNRESET", "it broke the connection off"},
                                 {"CONNECTION_CLOSED", "it ended before it answered"},
                                 {"ENOENT", "its program is not there"}};

/**
 * text without a sign, one character and a space, at its start.
 *
 * @implNote Which sign it is depends on the terminal: on Windows U+2714 in Windows Terminal and U+221A in any other.
 */
static const char *without_sign(const char *text) {
    const char *at = text;
    if (*at != '\0') {
        at++;
    }
    while (((unsigned char)*at & 0xC0) == 0x80) {
        at++;
    }
    return *at == ' ' ? at + 1 : text;
}

static const char *state_at(const char *text) {
    for (size_t index = 0; index < sizeof STATES / sizeof *STATES; index++) {
        if (strncmp(text, STATES[index].theirs, strlen(STATES[index].theirs)) == 0) {
            return STATES[index].ours;
        }
    }
    return NULL;
}

/** The last place in line where one of STATES stands, *state set to it; NULL for none. */
static const char *find_state(const char *line, const char **state) {
    const char *found = NULL;
    for (const char *at = strstr(line, STATE_MARK); at != NULL; at = strstr(at + 1, STATE_MARK)) {
        const char *here = state_at(without_sign(at + strlen(STATE_MARK)));
        if (here != NULL) {
            found = at;
            *state = here;
        }
    }
    return found;
}

static const char *fault_in(const char *text) {
    for (size_t index = 0; index < sizeof FAULTS / sizeof *FAULTS; index++) {
        if (strstr(text, FAULTS[index].theirs) != NULL) {
            return FAULTS[index].ours;
        }
    }
    return NULL;
}

/** The server a line `<name>: <where it is> - <how it is>` tells of, the line cut at its name. */
static cJSON *read_line(char *line, char *name_end) {
    const char *state = NULL;
    const char *said = find_state(name_end, &state);
    const char *why = state != NULL && strcmp(state, "failed") == 0 ? fault_in(said) : NULL;
    cJSON *server = cJSON_CreateObject();
    *name_end = '\0';
    return whole_or_nothing(server, server != NULL && cJSON_AddStringToObject(server, "id", line) != NULL &&
                                        add_visible(server, "name", line) &&
                                        add_optional_text(server, "state", state) && add_optional_text(server, "why", why));
}

/** Cuts the line at *text off and moves *text to the one after it, NULL behind the last; answers the line. */
static char *next_line(char **text) {
    char *line = *text;
    char *end = strchr(line, '\n');
    *text = end == NULL ? NULL : end + 1;
    line[strcspn(line, "\r\n")] = '\0';
    return line;
}

/** @implNote The servers stand between two empty lines. What follows is advice, which names their arguments again. */
static cJSON *read_lines(char *text) {
    cJSON *servers = cJSON_CreateArray();
    int is_whole = servers != NULL;
    int empty_lines = 0;
    while (is_whole && text != NULL && empty_lines < 2) {
        char *line = next_line(&text);
        char *name_end = strstr(line, ": ");
        empty_lines += line[0] == '\0';
        is_whole = empty_lines == 0 || name_end == NULL || add_list_item(servers, read_line(line, name_end));
    }
    return whole_or_nothing(servers, is_whole);
}

/** @implNote What a check that failed wrote may hold a key as well, so only its exit code is told. */
static cJSON *read_check(const spisor_program_asked_place *place, const cli_quiet_answer *said, cJSON **refusal) {
    (void)place;
    if (said->exit_code == 0 && !said->is_output_cut) {
        return read_lines(said->output);
    }
    char code[32];
    snprintf(code, sizeof code, "%d", said->exit_code);
    const char *message[2] = {"claude mcp list ended with ", code};
    *refusal = cli_refusal(message, 2, "run `claude mcp list` in a terminal of its own to see all it says");
    return NULL;
}

static const char *const WORDS[] = {"mcp", "list", NULL};

const spisor_program_question CLAUDE_SERVER_CHECK = {WORDS, CHECK_MILLISECONDS, read_check, 0, 0};
