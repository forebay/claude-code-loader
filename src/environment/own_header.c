#include "environment/own_header.h"

#include <string.h>

#include "claude.h"
#include "environment/layer_refusal.h"
#include "environment/variable_names.h"
#include "front_door.h"
#include "program/environment.h"
#include "spisor/allocation.h"
#include "text.h"

#define EFFECT ", which drops the header " FRONT_DOOR_PLUGIN " needs to send your own login on"
#define SPACES " \t\r"
#define BYTES_PER_ESCAPE 3

int is_header_left_to_us(const cJSON *layers, cJSON **refusal) {
    const cJSON *layer;
    *refusal = NULL;
    cJSON_ArrayForEach(layer, layers) {
        if (may_outrank_ours(layer) && spisor_program_variable(member(layer, "env"), CLAUDE_HEADERS_VARIABLE) != NULL) {
            *refusal = detour_refusal(layer, &(detour){CLAUDE_HEADERS_VARIABLE, EFFECT, "set ",
                                                       " in your own environment, and take it out of "});
            return 0;
        }
    }
    return 1;
}

/** @implNote The front door escapes its own address the same way before it compares the two. */
static char *escaped(const char *text) {
    static const char DIGITS[] = "0123456789ABCDEF";
    char *written = spisor_memory_allocate(strlen(text) * BYTES_PER_ESCAPE + 1);
    char *end = written;
    if (written == NULL) {
        return NULL;
    }
    for (const unsigned char *byte = (const unsigned char *)text; *byte != '\0'; byte++) {
        if (*byte > ' ' && *byte <= '~') {
            *end++ = (char)*byte;
        } else {
            *end++ = '%';
            *end++ = DIGITS[*byte >> 4];
            *end++ = DIGITS[*byte & 15];
        }
    }
    *end = '\0';
    return written;
}

static char lower_case(char letter) {
    return letter >= 'A' && letter <= 'Z' ? (char)(letter - 'A' + 'a') : letter;
}

/** Whether line, a header as "name: value", is the one this program adds. */
static int is_ours(const char *line) {
    const char *expected = FRONT_DOOR_UPSTREAM_HEADER;
    line += strspn(line, SPACES);
    while (*expected != '\0' && lower_case(*line) == *expected) {
        line++;
        expected++;
    }
    return *expected == '\0' && line[strspn(line, SPACES)] == ':';
}

/** The lines of headers but ours, each with its end; NULL when memory runs out. */
static char *users_headers(const char *headers) {
    char *kept = spisor_memory_allocate(strlen(headers) + 2);
    char *end = kept;
    if (kept == NULL) {
        return NULL;
    }
    while (*headers != '\0') {
        size_t length = strcspn(headers, "\n");
        if (length > 0 && !is_ours(headers)) {
            memcpy(end, headers, length);
            end += length;
            *end++ = '\n';
        }
        headers += length;
        headers += *headers == '\n';
    }
    *end = '\0';
    return kept;
}

int tell_upstream(cJSON *environment, const char *upstream) {
    if (upstream == NULL) {
        return 1;
    }
    const char *headers = spisor_program_variable(environment, CLAUDE_HEADERS_VARIABLE);
    char *users = users_headers(headers == NULL ? "" : headers);
    char *address = escaped(upstream);
    const char *parts[] = {users, FRONT_DOOR_UPSTREAM_HEADER ": ", address};
    char *whole = users == NULL || address == NULL ? NULL : spisor_joined_text(parts, sizeof parts / sizeof *parts);
    int is_told = whole != NULL && spisor_program_set_variable(environment, CLAUDE_HEADERS_VARIABLE, whole);
    spisor_memory_release(whole);
    spisor_memory_release(address);
    spisor_memory_release(users);
    return is_told;
}

int find_told_upstream(const cJSON *environment, char **upstream) {
    const char *line = spisor_program_variable(environment, CLAUDE_HEADERS_VARIABLE);
    *upstream = NULL;
    while (line != NULL && *line != '\0' && !is_ours(line)) {
        line += strcspn(line, "\n");
        line += *line == '\n';
    }
    if (line == NULL || *line == '\0') {
        return 1;
    }
    const char *value = strchr(line, ':') + 1;
    value += strspn(value, SPACES);
    size_t length = strcspn(value, "\n" SPACES);
    *upstream = length == 0 ? NULL : spisor_memory_allocate(length + 1);
    if (*upstream != NULL) {
        memcpy(*upstream, value, length);
        (*upstream)[length] = '\0';
    }
    return length == 0 || *upstream != NULL;
}

int forget_upstream(cJSON *environment) {
    const char *headers = spisor_program_variable(environment, CLAUDE_HEADERS_VARIABLE);
    char *users = users_headers(headers == NULL ? "" : headers);
    size_t length = users == NULL ? 0 : strlen(users);
    int is_forgotten = users != NULL;
    if (length > 0) {
        users[length - 1] = '\0';
        is_forgotten = spisor_program_set_variable(environment, CLAUDE_HEADERS_VARIABLE, users);
    } else if (is_forgotten) {
        forget_variable(environment, CLAUDE_HEADERS_VARIABLE);
    }
    spisor_memory_release(users);
    return is_forgotten;
}
