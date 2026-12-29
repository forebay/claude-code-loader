#ifndef SAID_H
#define SAID_H

#include "cJSON.h"
#include "cli/quiet_run.h"

/** @file What a change said, and picking from the JSON of a command what a page needs. */

/**
 * spisor_program_said_json of the last line that is not blank alone, which is where a change that tells its progress first
 * puts it. The way out of a refusal is SPISOR_PROGRAM_LOOK_AGAIN, since the change may be done whatever it said.
 */
cJSON *said_of_change(const cli_quiet_answer *answer, const char *command, cJSON **refusal);

/** value when it is an array, so its items can be gone through, else NULL. */
const cJSON *items_of(const cJSON *value);

/** `value`, freed when it is not whole; then NULL, as after memory ran out. */
cJSON *whole_or_nothing(cJSON *value, int is_whole);

/** Adds item to object under `name`, and frees it when that fails; 0 for a NULL item too. */
int add_new_item(cJSON *object, const char *name, cJSON *item);

/** As add_new_item, to the end of list. */
int add_list_item(cJSON *list, cJSON *item);

/** Adds a copy of what `from` holds under `name` to `to` as `as`, null when it is not a text; 0 when memory runs out. */
int add_text_or_null(cJSON *to, const char *as, const cJSON *from, const char *name);

/** As add_text_or_null, for a number. */
int add_number_or_null(cJSON *to, const char *as, const cJSON *from, const char *name);

#endif
