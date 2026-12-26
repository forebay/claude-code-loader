#include "ask.h"

#include <string.h>

#include "cli/refusal.h"
#include "now.h"
#include "spisor/allocation.h"
#include "spisor/mutex.h"
#include "text.h"
#include "thread.h"

#define MOST_BYTES ((size_t)8 * 1024 * 1024)

/** @implNote `lock` holds `known` and `is_left` alone: the rest is the asking thread's, or the runner's while it runs. */
struct claude_asker {
    const claude_place *place;
    const claude_question *question;
    spisor_mutex lock;
    claude_answer known;
    int is_left;
    int is_started;
    runtime_thread runner;
    cli_quiet_stop *stop;
    cJSON *arguments;
};

claude_asker *claude_open_asker(const claude_place *place, const claude_question *question) {
    static const spisor_mutex UNHELD = SPISOR_MUTEX_INIT;
    claude_asker *asker = spisor_memory_allocate_zeroed(1, sizeof *asker);
    if (asker != NULL) {
        asker->place = place;
        asker->question = question;
        asker->lock = UNHELD;
    }
    return asker;
}

void claude_free_answer(claude_answer *answer) {
    cJSON_Delete(answer->value);
    cJSON_Delete(answer->refusal);
    cJSON_Delete(answer->earlier);
    memset(answer, 0, sizeof *answer);
}

/** Puts the value there was behind what comes now. The lock is held. */
static void set_value_aside(claude_answer *known) {
    if (known->value != NULL) {
        cJSON_Delete(known->earlier);
        known->earlier = known->value;
        known->earlier_at = known->answered_at;
    }
    known->value = NULL;
    known->answered_at = 0;
    cJSON_Delete(known->refusal);
    known->refusal = NULL;
}

static void set_answered(claude_answer *known, cJSON *value) {
    cJSON_Delete(known->earlier);
    known->earlier = NULL;
    known->earlier_at = 0;
    known->value = value;
    known->answered_at = now_milliseconds();
    known->state = CLAUDE_ANSWERED;
}

/** Takes value or refusal, either NULL, as what came of the run, unless it was left. */
static void settle(claude_asker *asker, cJSON *value, cJSON *refusal) {
    spisor_mutex_lock(&asker->lock);
    int is_left = asker->is_left;
    if (!is_left && value != NULL) {
        set_answered(&asker->known, value);
    } else if (!is_left) {
        asker->known.refusal = refusal;
        asker->known.state = CLAUDE_FAILED;
    }
    spisor_mutex_unlock(&asker->lock);
    if (is_left || value != NULL) {
        cJSON_Delete(refusal);
    }
    if (is_left) {
        cJSON_Delete(value);
    } else if (asker->place->changed != NULL) {
        asker->place->changed(asker->place->context);
    }
}

static void run_question(void *argument) {
    claude_asker *asker = argument;
    const claude_place *place = asker->place;
    cli_quiet_run run = {.executable = place->binary,
                         .arguments = asker->arguments,
                         .environment = place->environment,
                         .directory = place->directory,
                         .timeout_milliseconds = asker->question->timeout_milliseconds,
                         .most_bytes = MOST_BYTES,
                         .stop = asker->stop};
    cli_quiet_answer said;
    cJSON *refusal = NULL;
    cJSON *value = NULL;
    if (cli_run_quietly(&run, &said, &refusal)) {
        value = asker->question->read(place, &said, &refusal);
        cli_free_quiet_answer(&said);
    }
    settle(asker, value, refusal);
}

/** Waits for the runner's end and frees what its run held. */
static void end_run(claude_asker *asker) {
    if (asker->is_started) {
        runtime_thread_join(&asker->runner);
        asker->is_started = 0;
    }
    cli_free_quiet_stop(asker->stop);
    asker->stop = NULL;
    cJSON_Delete(asker->arguments);
    asker->arguments = NULL;
}

static cJSON *arguments_of(const claude_question *question, const cJSON *more) {
    cJSON *arguments = cJSON_CreateArray();
    int is_whole = arguments != NULL;
    for (const char *const *word = question->words; is_whole && *word != NULL; word++) {
        is_whole = add_text_to(arguments, *word);
    }
    const cJSON *item;
    cJSON_ArrayForEach(item, more) {
        is_whole = is_whole && add_text_to(arguments, cJSON_GetStringValue(item));
    }
    if (!is_whole) {
        cJSON_Delete(arguments);
        return NULL;
    }
    return arguments;
}

static int is_asking(claude_asker *asker) {
    spisor_mutex_lock(&asker->lock);
    int is_asking = asker->known.state == CLAUDE_ASKING;
    spisor_mutex_unlock(&asker->lock);
    return is_asking;
}

static void set_asking(claude_asker *asker) {
    spisor_mutex_lock(&asker->lock);
    set_value_aside(&asker->known);
    asker->known.state = CLAUDE_ASKING;
    asker->known.asked_at = now_milliseconds();
    asker->is_left = 0;
    spisor_mutex_unlock(&asker->lock);
}

static cJSON *no_thread_refusal(void) {
    const char *message = "the system started no thread to ask on";
    return cli_refusal(&message, 1, "close other programs, then ask again");
}

int claude_ask(claude_asker *asker, const cJSON *more) {
    if (is_asking(asker)) {
        return 0;
    }
    end_run(asker);
    set_asking(asker);
    asker->arguments = arguments_of(asker->question, more);
    asker->stop = cli_open_quiet_stop();
    if (asker->arguments == NULL || asker->stop == NULL) {
        settle(asker, NULL, NULL);
        return 1;
    }
    asker->is_started = runtime_thread_start(&asker->runner, run_question, asker);
    if (!asker->is_started) {
        settle(asker, NULL, no_thread_refusal());
    }
    return 1;
}

static cJSON *copy_of(const cJSON *value, int *is_whole) {
    cJSON *copy = value == NULL ? NULL : cJSON_Duplicate(value, 1);
    *is_whole = *is_whole && (value == NULL || copy != NULL);
    return copy;
}

int claude_look(claude_asker *asker, claude_answer *answer) {
    int is_whole = 1;
    spisor_mutex_lock(&asker->lock);
    *answer = asker->known;
    answer->value = copy_of(asker->known.value, &is_whole);
    answer->refusal = copy_of(asker->known.refusal, &is_whole);
    answer->earlier = copy_of(asker->known.earlier, &is_whole);
    spisor_mutex_unlock(&asker->lock);
    if (!is_whole) {
        claude_free_answer(answer);
    }
    return is_whole;
}

void claude_leave(claude_asker *asker) {
    spisor_mutex_lock(&asker->lock);
    int is_asking = asker->known.state == CLAUDE_ASKING;
    asker->is_left = is_asking;
    if (is_asking) {
        asker->known.state = CLAUDE_NOT_ASKED;
        asker->known.asked_at = 0;
    }
    spisor_mutex_unlock(&asker->lock);
    if (is_asking && asker->stop != NULL) {
        cli_request_quiet_stop(asker->stop);
    }
    end_run(asker);
}

void claude_close_asker(claude_asker *asker) {
    if (asker == NULL) {
        return;
    }
    claude_leave(asker);
    claude_free_answer(&asker->known);
    spisor_memory_release(asker);
}
