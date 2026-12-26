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
 * Who answers the check of auto mode, from what model_choices answers: {answeredBy, model, name, offer}. The first three are
 * those of Sonnet's slot, whose `answer` is `name`, which may be the model whose actions are checked. `offer` is what the page
 * says to offer Sonnet to the user's login (model_words.h), null where it offers nothing. has_own_login is what
 * is_own_login_settled says (settled_login.h). NULL when memory runs out.
 *
 * It says who is asked and never that the check works, which no one here can know.
 */
cJSON *auto_mode_check(const cJSON *choices, int has_own_login);

#endif
