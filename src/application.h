#ifndef APPLICATION_H
#define APPLICATION_H

#include "cJSON.h"

/** @file Claude Code itself: whether it can be used, and the vendor's own way to get it when it cannot. */

/**
 * How Claude Code is, from binary, its path or NULL when claude_find found none or `is_refused`, and version, the answer to
 * CLAUDE_VERSION_QUESTION or NULL without one: {state, version, lowest, command}. `state` is `missing`, `too-old`,
 * `usable`, or `unknown` where the search was refused and while no version was read, whose answer then says why; `version`
 * is null without one, and `lowest` the lowest version this loader works with. `command` is null for a usable and an unknown
 * one, else {text, executable, arguments}: `text` is the vendor's command as it stands in their documentation, which the
 * page shows and asks about, and the others are for run_application_command. NULL when memory runs out.
 */
cJSON *application_state(const char *binary, int is_refused, const cJSON *version, const cJSON *environment);

/**
 * Runs command in this terminal, which the page handed over, when `agreed`, the text the user said yes to, is the one
 * command shows: 1 with *exit_code set. 0 with *refusal set when they agreed to something else, with nothing run, or when it
 * could not be started, and with it NULL when memory runs out.
 *
 * An exit code tells nothing of the vendor's installer, whose last program is a shell. Afterwards claude_find looks on the
 * PATH and in the vendor's folder again, claude_finish_registration registers this loader in what it finds, and the page
 * asks for the version.
 */
int run_application_command(const cJSON *command, const char *agreed, const cJSON *environment, int *exit_code,
                            cJSON **refusal);

/** Where the vendor's installer puts Claude Code for the user of environment, freed; NULL when that is not known. */
char *vendors_binary(const cJSON *environment);

#endif
