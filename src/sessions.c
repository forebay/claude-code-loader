#include "sessions.h"

#include <string.h>

#include "cli/refusal.h"
#include "said.h"
#include "text.h"

#define SESSIONS_MILLISECONDS 30000

/** A word of Claude Code's and what this loader says for it. */
typedef struct word_pair {
    const char *theirs;
    const char *ours;
} word_pair;

static const word_pair STATES[] = {{"busy", "busy"}, {"waiting", "waiting"}, {"idle", "idle"},
                                   {"working", "busy"}, {"blocked", "waiting"}, {"done", "done"},
                                   {"failed", "failed"}, {"stopped", "stopped"}};

static const word_pair WAITS[] = {{"permission prompt", "your permission"},
                                  {"input needed", "your answer"},
                                  {"sandbox request", "your permission to leave the sandbox"},
                                  {"worker request", "your answer to one of its workers"},
                                  {"dialog open", "an open dialog"}};

/** What pairs say for word, or otherwise. */
static const char *in_our_words(const word_pair *pairs, size_t count, const char *word, const char *otherwise) {
    for (size_t index = 0; word != NULL && index < count; index++) {
        if (strcmp(pairs[index].theirs, word) == 0) {
            return pairs[index].ours;
        }
    }
    return otherwise;
}

/** @implNote A session in the background tells its state in `state` and, while its process lives, `status` beside it. */
static const char *state_of(const cJSON *session) {
    const char *told = json_text(session, "state");
    return in_our_words(STATES, sizeof STATES / sizeof *STATES, told != NULL ? told : json_text(session, "status"), NULL);
}

static int add_known_text(cJSON *object, const char *name, const char *text) {
    return (text == NULL ? cJSON_AddNullToObject(object, name) : cJSON_AddStringToObject(object, name, text)) != NULL;
}

static cJSON *words_of(const char *word, const char *id) {
    const char *words[2] = {word, id};
    return id == NULL ? cJSON_CreateNull() : cJSON_CreateStringArray(words, 2);
}

static cJSON *read_session(const cJSON *told) {
    cJSON *session = cJSON_CreateObject();
    const char *kind = json_text(told, "kind");
    const char *waits = json_text(told, "waitingFor");
    int is_background = kind != NULL && strcmp(kind, "background") == 0;
    int is_whole = session != NULL && add_text_or_null(session, "id", told, "sessionId") &&
                   add_text_or_null(session, "name", told, "name") && add_text_or_null(session, "folder", told, "cwd") &&
                   cJSON_AddBoolToObject(session, "isBackground", is_background) != NULL &&
                   add_known_text(session, "state", state_of(told)) &&
                   add_known_text(session, "waitsFor", in_our_words(WAITS, sizeof WAITS / sizeof *WAITS, waits, waits)) &&
                   add_number_or_null(session, "startedAt", told, "startedAt") &&
                   add_new_item(session, "open", words_of("attach", is_background ? json_text(told, "id") : NULL));
    return whole_or_nothing(session, is_whole);
}

static cJSON *read_sessions(const claude_place *place, const cli_quiet_answer *said, cJSON **refusal) {
    cJSON *told = said_json(said, "agents --json --all", refusal);
    (void)place;
    if (told != NULL && !cJSON_IsArray(told)) {
        const char *message = "claude agents --json --all did not answer with a list";
        *refusal = cli_refusal(&message, 1, "update Claude Code, or this loader when Claude Code is newer");
        cJSON_Delete(told);
        return NULL;
    }
    cJSON *sessions = told == NULL ? NULL : cJSON_CreateArray();
    int is_whole = sessions != NULL;
    const cJSON *session;
    cJSON_ArrayForEach(session, told) {
        is_whole = is_whole && (!cJSON_IsObject(session) || add_list_item(sessions, read_session(session)));
    }
    cJSON_Delete(told);
    return whole_or_nothing(sessions, is_whole);
}

static const char *const WORDS[] = {"agents", "--json", "--all", NULL};

const claude_question CLAUDE_SESSIONS_QUESTION = {WORDS, SESSIONS_MILLISECONDS, read_sessions};

static int is_among(const cJSON *sessions, const char *id) {
    const cJSON *session;
    cJSON_ArrayForEach(session, sessions) {
        const char *other = json_text(session, "id");
        if (other != NULL && strcmp(other, id) == 0) {
            return 1;
        }
    }
    return 0;
}

static cJSON *with_words_to_resume(const cJSON *seen, const char *id) {
    cJSON *session = cJSON_Duplicate(seen, 1);
    return whole_or_nothing(session, session != NULL && add_new_item(session, "open", words_of("--resume", id)));
}

cJSON *earlier_sessions(const cJSON *seen, const cJSON *open) {
    cJSON *earlier = cJSON_CreateArray();
    int is_whole = earlier != NULL;
    const cJSON *session;
    cJSON_ArrayForEach(session, seen) {
        const char *id = json_text(session, "id");
        is_whole = is_whole && (id == NULL || is_among(open, id) || add_list_item(earlier, with_words_to_resume(session, id)));
    }
    return whole_or_nothing(earlier, is_whole);
}
