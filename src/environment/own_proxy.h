#ifndef ENVIRONMENT_OWN_PROXY_H
#define ENVIRONMENT_OWN_PROXY_H

#include "cJSON.h"
#include "environment/session.h"

/** @file The proxy the user's variables name, which Claude Code would ask for the front door too, with its secret address. */

/**
 * Whether what pass_proxy_by adds is what Claude Code goes by: not where one of layers (settings_layers.h) that may outrank
 * this program's own settings sets the exceptions without this computer while a proxy is set. An emptied one is none. 0 with *refusal set, naming the settings and the way out,
 * or with it NULL when memory runs out.
 */
int is_proxy_passed_by(const claude_session *session, const cJSON *layers, cJSON **refusal);

/** Whether variables name a proxy. */
int names_proxy(const cJSON *variables);

/** Whether the variable called name names a proxy. */
int is_proxy_variable(const char *name);

/** Whether the variable called name says what no proxy is asked for. */
int is_proxy_exceptions(const char *name);

/**
 * Adds this computer to the exceptions of environment under both names, keeping what the user has there; 0 when memory runs
 * out.
 *
 * @implNote Of one name alone, the other empty or missing, that other gets a copy, since a program that reads that first would lose the user's.
 */
int pass_proxy_by(cJSON *environment);

#endif
