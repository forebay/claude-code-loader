#ifndef MODEL_ANSWERS_H
#define MODEL_ANSWERS_H

#include "cJSON.h"
#include "forebay/routing.h"

/** What decides who answers Claude Code, all of it borrowed. */
typedef struct model_question {
    const forebay_routing_definition *flow;
    /** The front door's setting `routing`, a record, with the user's map in it. */
    const cJSON *routing;
    /** Every provider that is on, {name, models}: the models it offers, {id, name} each, null while it has not said. */
    const cJSON *providers;
    int has_own_login;
    /** Why it cannot be told what the user chose, NULL when it can. */
    const char *doubt;
} model_question;

/**
 * Who answers each of Claude Code's four tiers, in the order of CLAUDE_TIERS: {answeredBy, provider, model}, `answeredBy`
 * being `model`, for the one the other two name, `login`, for the user's own login, or `nobody`. NULL with *refusal set when
 * the map cannot be read, naming where, and with it NULL when memory runs out.
 *
 * @implNote The front door's own service is asked for the first step of a request, so what a page says and what a prompt
 * meets cannot differ. A model of a provider that has not said what it offers counts as offered, as nothing speaks against it.
 */
cJSON *model_answers(const model_question *question, cJSON **refusal);

#endif
