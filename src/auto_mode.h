#ifndef AUTO_MODE_H
#define AUTO_MODE_H

#include "model_words.h"
#include "program/asker.h"

/**
 * Asks for the rules auto mode goes by, the user's among them: {allow, softDeny, hardDeny, environment}, each an array of
 * {title, text}, `text` null for a rule of one part. `allow` is what runs, `softDeny` what does not run unless the user
 * asked for it, `hardDeny` what never runs, and `environment` what the check is told of where it is.
 */
extern const spisor_program_question CLAUDE_AUTO_MODE_QUESTION;

/**
 * Who answers the check of auto mode, from what model_choices answers: {answeredBy, model, name, offer}. The first three are
 * those of Sonnet's slot, whose `answer` is `name`, which may be the model whose actions are checked. `offer` is what the page
 * says to offer Sonnet to login, the user's own and NULL for none (model_words.h), null where it offers nothing. NULL when
 * memory runs out.
 *
 * It says who is asked and never that the check works, which no one here can know.
 */
cJSON *auto_mode_check(const cJSON *choices, const model_login *login);

/**
 * The variable that has another model than Claude Code's own Sonnet asked, by environment with layers (settings_layers.h),
 * NULL where they cannot be read, set over it: {value, variable, file, isManaged}, the last two as start_overruled has them;
 * a JSON null for none. NULL when memory runs out.
 *
 * @implNote By the messages in Claude Code 2.1.358, not measured: CLAUDE_CHECK_VARIABLE names the model, and is ignored where
 * a model comes from the server or an organization does not allow the one named. CLAUDE_CHECK_TIER_VARIABLE names it as well, and
 * is passed by for its own Sonnet where that model cannot check. So neither tells who answers in the end.
 */
cJSON *auto_mode_named(const cJSON *environment, const cJSON *layers);

#endif
