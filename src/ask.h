#ifndef ASK_H
#define ASK_H

#include <stdint.h>

#include "cJSON.h"
#include "cli/quiet_run.h"

/**
 * @file
 * How a page asks Claude Code something: a command of its own, run on a thread while the page stands, and its answer with
 * the time it came. One claude_asker is one place of a page and asks one thing at a time.
 */

/**
 * Where every command runs: Claude Code's absolute path, the user's environment as users_own_environment answers it
 * (environment/own_environment.h), which a `cc` around this one has not changed, and the folder the user is in. `changed`
 * is told, with `context` and always on another thread than the one that asks, that an asker has something new; it must not
 * wait for that thread, and may be told until the asker is closed.
 */
typedef struct claude_place {
    const char *binary;
    const cJSON *environment;
    const char *directory;
    void *context;
    void (*changed)(void *context);
} claude_place;

/**
 * What a page asks: the words after `claude`, how long they may take, and what of the answer the page needs. `read`
 * answers it as plain JSON, freed by the asker, or NULL with *refusal set, NULL when memory ran out. It runs on the
 * asker's thread.
 */
typedef struct claude_question {
    const char *const *words;
    unsigned timeout_milliseconds;
    cJSON *(*read)(const claude_place *place, const cli_quiet_answer *said, cJSON **refusal);
    /** Whether it changes something, so that one cut short may be done, not done or done in part. */
    int is_change;
} claude_question;

/** The way out where nobody knows what came of a change. */
#define CLAUDE_LOOK_AGAIN "look at the list again to see how it is now"

typedef enum claude_answer_state {
    CLAUDE_NOT_ASKED,
    CLAUDE_ASKING,
    CLAUDE_ANSWERED,
    CLAUDE_FAILED
} claude_answer_state;

/**
 * What is known now. `value` is there only when it is the answer to the last question, with the time it came,
 * `answered_at`; `refusal`, a {message, fix}, only when that failed, and NULL too when memory ran out. While it is asked
 * again and after a failure the last value there was stands in `earlier`, for a page that shows it as what it is, with
 * its time; of a change nothing does, since the next may be of something else. Times are milliseconds since 1970, 0 for none.
 */
typedef struct claude_answer {
    claude_answer_state state;
    int64_t asked_at;
    cJSON *value;
    int64_t answered_at;
    cJSON *refusal;
    cJSON *earlier;
    int64_t earlier_at;
} claude_answer;

typedef struct claude_asker claude_asker;

/** An asker of question, both borrowed until it is closed; NULL when memory runs out. */
claude_asker *claude_open_asker(const claude_place *place, const claude_question *question);

/**
 * Asks, with `more`, an array of strings or NULL, after the question's words: 1 when it is asked now, or has failed at once,
 * which the state then tells and `changed` does not; 0 when it is still being asked and nothing changed. Asking, waiting,
 * leaving, stopping and closing are one thread's.
 */
int claude_ask(claude_asker *asker, const cJSON *more);

/** Copies what is known now, from any thread, for claude_free_answer; 0 with nothing to free when memory runs out. */
int claude_look(claude_asker *asker, claude_answer *answer);

void claude_free_answer(claude_answer *answer);

/**
 * For a page that is left: ends the command of a question, with all it started, before this returns; then it is as if it
 * had not been asked. A change goes on beside it.
 */
void claude_leave(claude_asker *asker);

/**
 * Waits up to `milliseconds` for a command that runs: 1 once none does. For a `cc` that is closed while a change runs, which
 * waits a while, says what still runs and then stops it.
 */
int claude_wait(claude_asker *asker, unsigned milliseconds);

/** claude_leave, that also ends a change; one that had not said what came of it has then failed with CLAUDE_LOOK_AGAIN. */
void claude_stop(claude_asker *asker);

/** claude_stop, and frees the asker; nothing for NULL. */
void claude_close_asker(claude_asker *asker);

#endif
