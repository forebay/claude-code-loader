#ifndef MODEL_WORDS_H
#define MODEL_WORDS_H

#include "cJSON.h"

/**
 * @file
 * What a page says of the models, made of what model_choices.h answers. Each text is the caller's to free. NULL is nothing to
 * say with *is_out_of_memory left as it is, or memory that ran out with it set to 1.
 */

/** What the user's own login is called in a table, and in a sentence. */
#define MODEL_LOGIN_LABEL "Claude login"
#define MODEL_LOGIN_NAME "your " MODEL_LOGIN_LABEL

/** What every change of a model means for the windows that are open. */
extern const char MODEL_CHANGE_ON_OPEN_WINDOWS[];

/** What entry of a slot's `chain` is called, one that is gone said to be so. */
char *model_entry_said(const cJSON *entry, int *is_out_of_memory);

/** Who answers slot now, for a table. */
char *model_answer_said(const cJSON *slot, int *is_out_of_memory);

/** Which model chosen for slot is gone, who answers in its place, and what to do where nobody does. */
char *model_gone_said(const cJSON *slot, int *is_out_of_memory);

/**
 * What a change that turns the choices `before` into `after` has answered by somebody else, for the page to say before it is
 * made: with no model left chosen who answers then, else each tier whose answer changes.
 */
char *model_change_said(const cJSON *before, const cJSON *after, int *is_out_of_memory);

/**
 * The offer to give Sonnet to the user's login for the safety check of auto mode, with what goes to Anthropic then, where they
 * have one, as has_own_login says, chose nothing for Sonnet, and another model answers it.
 */
char *model_check_offer(const cJSON *choices, int has_own_login, int *is_out_of_memory);

#endif
