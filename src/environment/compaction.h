#ifndef ENVIRONMENT_COMPACTION_H
#define ENVIRONMENT_COMPACTION_H

#include "cJSON.h"
#include "environment/variables.h"

/**
 * Has Claude Code shorten a conversation early enough for every model that may take over from the user's own login, and
 * says from how many tokens on. Claude Code asks that login for a model it knows, whose own context it goes by, so no limit
 * of the window variable reaches such a conversation.
 *
 * What is left free is the reply, the model's output limit or its share of the context, whichever is less, and what one
 * turn adds. A model too small for the least window Claude Code takes is told by the percentage of it. Nothing is handed
 * over a variable the user set; 0 when memory runs out.
 */
int add_compaction(cJSON *environment, const session_facts *facts, cJSON *warnings);

#endif
