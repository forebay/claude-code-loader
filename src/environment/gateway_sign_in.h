#ifndef ENVIRONMENT_GATEWAY_SIGN_IN_H
#define ENVIRONMENT_GATEWAY_SIGN_IN_H

#include "cJSON.h"

/**
 * Whether no settings of layers (settings_layers.h) have the user sign in to a gateway of an organization, whose token
 * Claude Code goes by before every other login; 0 with *refusal set, or with it NULL when memory runs out.
 *
 * @implNote By https://code.claude.com/docs/en/claude-apps-gateway, read on 2026-12-27: without such a setting `/login`
 * offers no gateway. The sign-in itself lies among the tokens, which are not read for it, so one that outlived its setting
 * is not seen.
 */
int is_gateway_unasked(const cJSON *layers, cJSON **refusal);

#endif
