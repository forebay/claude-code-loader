#ifndef ENVIRONMENT_SETTINGS_LAYERS_H
#define ENVIRONMENT_SETTINGS_LAYERS_H

#include "cJSON.h"
#include "claude.h"
#include "environment/session.h"

/** How a refusal over what an organization manages ends: whoever reads it can change none of it, so it names no change. */
#define MANAGED_END "cc cannot be used here"
#define MANAGED_ASK "ask whoever manages this computer"
#define MANAGED_WAY_OUT "start " CLAUDE_LABEL " with `" CLAUDE_BINARY "`, or " MANAGED_ASK

/**
 * What every settings Claude Code started for session reads sets, the one that wins last: the user's file, the project's
 * two (settings_files.h), those of them `--setting-sources` leaves, the last `--settings`, a file or JSON itself, and what
 * an organization manages (managed_settings.h), its user's part of the registry first and its machine's last. An array of
 * layers, each {name, kind, isPolicy, isPassedOver, hasKeyHelper, env}, asked with the functions below: `name` is what the
 * user is told it is, `hasKeyHelper` whether it names a helper that gives a key, null when it leaves that to those before
 * it, and `env` its variables as the texts Claude Code makes of them. What it answers for a project's servers stands beside
 * them under its own names, CLAUDE_ALL_SERVERS_SETTING and the two behind it. NULL with *refusal set when one that is there
 * cannot be read, since Claude Code reads some that this program does not, and with it NULL when memory runs out.
 *
 * @implNote Measured with Claude Code 2.1.358 on Linux; the registry, and that a helper is taken from the highest alone that
 * manages anything, are by its documentation. Not read here are the settings an organization hands out from a server, in a
 * configuration profile of macOS or by a `policyHelper`, and those WSL takes from Windows.
 */
cJSON *claude_settings_layers(const claude_session *session, cJSON **refusal);

/** Whether an organization manages layer. */
int is_managed_layer(const cJSON *layer);

/** Whether layer is the project's `settings.json`, which comes with its repository. */
int is_shared_layer(const cJSON *layer);

/** Whether layer is the user's own for the project alone, `settings.local.json`. */
int is_local_layer(const cJSON *layer);

/**
 * Whether Claude Code goes by a setting of layer, one of layers, that is no variable: not when it is passed over, and not in
 * a managed file while the machine's part of the registry manages anything.
 */
int is_setting_layer(const cJSON *layers, const cJSON *layer);

/**
 * Whether layer is a `--settings` that may be none, behind `--` or beside an option this program does not know
 * (settings_arguments.h). It counts for nothing but an address.
 */
int is_doubtful_layer(const cJSON *layer);

/** Whether layer is a `--settings` behind `--`. */
int is_behind_options(const cJSON *layer);

/** Whether Claude Code does not go by layer: a doubtful one, and the user's part of the registry below another policy. */
int is_passed_over(const cJSON *layer);

/**
 * A copy of environment with the logins, and the variable that switches bare mode on, as Claude Code has them once layers
 * are set over it; NULL when memory runs out.
 */
cJSON *environment_with_logins_of(const cJSON *environment, const cJSON *layers);

/** Whether Claude Code is in bare mode (own_login.h), by the arguments of session or by settled, environment_with_logins_of. */
int is_bare_mode(const claude_session *session, const cJSON *settled);

/** Whether Claude Code gets a key from a helper under layers, in bare mode from that of `--settings` alone. */
int has_key_helper(const cJSON *layers, int is_bare);

/** The one of layers that has Claude Code left without a token, borrowed; NULL for none. */
const cJSON *token_emptying_layer(const cJSON *layers);

#endif
