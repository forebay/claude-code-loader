#ifndef AUTO_MODE_H
#define AUTO_MODE_H

#include "ask.h"

/**
 * Asks for the rules auto mode goes by, the user's among them: {allow, softDeny, hardDeny, environment}, each an array of
 * {title, text}, `text` null for a rule of one part. `allow` is what runs, `softDeny` what does not run unless the user
 * asked for it, `hardDeny` what never runs, and `environment` what the check is told of where it is.
 */
extern const claude_question CLAUDE_AUTO_MODE_QUESTION;

/**
 * Who answers the check of auto mode under map, the user's stored model map, NULL for none: {answeredBy, model, name,
 * offersLogin}. `answeredBy` is `login`, for Claude Code's own service on the user's login, or `model`, for the model of the
 * map `model` and `name` then name, which may be the one whose actions are checked. `offersLogin` is whether the page
 * offers to give Sonnet to the user's login, with the word that parts of the conversation then go to Anthropic; not where
 * the user chose a model for Sonnet. NULL when memory runs out.
 *
 * It says who is asked and never that the check works, which no one here can know.
 *
 * @implNote Claude Code asks for the check by the name `sonnet`. The front door answers that with what the map holds for it,
 * else for `default`, else with a model the user chose for another tier, and passes it on where they chose none.
 */
cJSON *auto_mode_check(const cJSON *map);

#endif
