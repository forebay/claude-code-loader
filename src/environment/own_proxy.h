#ifndef ENVIRONMENT_OWN_PROXY_H
#define ENVIRONMENT_OWN_PROXY_H

#include "cJSON.h"
#include "environment/session.h"

/** @file The proxy the user's variables name, which Claude Code would ask for the front door too, with its secret address. */

/**
 * Whether what pass_proxy_by adds is what Claude Code goes by: not where one of layers (settings_layers.h) sets the
 * exceptions without this computer while a proxy is set anywhere. 0 with *refusal set, naming the settings and the way out,
 * or with it NULL when memory runs out.
 */
int is_proxy_passed_by(const claude_session *session, const cJSON *layers, cJSON **refusal);

/**
 * Adds this computer to the exceptions of environment under both names, keeping what the user has there; 0 when memory runs
 * out.
 *
 * @implNote Of one name alone, the other empty or missing, that other gets a copy, since a program that reads that first would lose the user's.
 */
int pass_proxy_by(cJSON *environment);

#endif
