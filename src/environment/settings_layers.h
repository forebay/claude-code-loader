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
 * What every settings Claude Code started for session reads sets, the one that wins last: the state file, whose variables
 * alone count and which no option takes away, the user's file, the project's two (settings_files.h), from the folder
 * `--project-config-root` names where it is given, those of them `--setting-sources` leaves, the last `--settings`, a file or JSON itself, and what
 * an organization manages (managed_settings.h), its user's part of the registry first and its machine's last. An array of
 * layers, each {name, kind, isPolicy, isPassedOver, hasKeyHelper, startsClaude, gatewaySetting, modelSettings, startModel,
 * startMode, isAutoOff, isBypassOff, env}, asked with the functions below: `name` is what the
 * user is told it is, `hasKeyHelper` whether it names a helper that gives a key, null when it leaves that to those before
 * it, `gatewaySetting` the name of the one that has the user sign in to a gateway, null for none, `modelSettings` the names
 * of those of a model, `startModel` and `startMode` what it has a session start with, null for nothing, `isAutoOff` and
 * `isBypassOff` whether it switches that mode off, and `env` its variables as the texts Claude Code makes of them. What it answers for a project's
 * servers stands beside them under its own names, CLAUDE_ALL_SERVERS_SETTING and the two behind it. NULL with *refusal set
 * when one that is there cannot be read, since Claude Code reads some that this program does not, and with it NULL when
 * memory runs out. The refusal says what is wrong and what to do, and not what that means for the caller, which may be a page.
 *
 * @implNote Measured with Claude Code 2.1.358 on Linux; the registry, and that a helper is taken from the highest alone that
 * manages anything, are by its documentation. Not read here are the settings an organization hands out from a server, in a
 * configuration profile of macOS or by a `policyHelper`, and those WSL takes from Windows.
 */
cJSON *claude_settings_layers(const claude_session *session, cJSON **refusal);

/** Takes out of layers all that the last `--settings` holds, a file or JSON, for the caller to free; NULL for none. */
cJSON *take_given_settings(cJSON *layers);

/** Whether text, a value of `--settings`, is JSON to Claude Code and no path, which it tells by the braces around it. */
int is_json_argument(const char *text);

/** Whether layer is a file of the project, which whoever wrote a repository may have put there. */
int is_repositorys_layer(const cJSON *layer);

/** Whether an organization manages layer. */
int is_managed_layer(const cJSON *layer);

/** Whether layer is the user's own file for every folder. */
int is_users_layer(const cJSON *layer);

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
 *
 * @implNote Measured with Claude Code 2.1.358: it uses no CLAUDE_CODE_OAUTH_TOKEN of the project's two files, so none counts
 * here and in variable_in_force.
 */
cJSON *environment_with_logins_of(const cJSON *environment, const cJSON *layers);

/**
 * What Claude Code has the variable called name as once layers are set over environment, borrowed, with the layer that says so
 * in *setter, NULL for environment; NULL for nothing and for an empty one.
 */
const char *variable_in_force(const cJSON *environment, const cJSON *layers, const char *name, const cJSON **setter);

/**
 * Whether Claude Code goes by an address in layers wherever it is started, whatever its variables say: not by that of a
 * project, which it reads only once the user trusts it.
 *
 * @implNote Measured with Claude Code 2.1.358: with one in the user's file and another in the variable, a helper's key goes to
 * the first alone.
 */
int is_address_settled(const cJSON *layers);

/** Adds to said where a value comes from: {variable, file, isManaged}, both texts null for none; 0 when memory runs out. */
int add_setter(cJSON *said, const char *variable, const cJSON *setter);

/** Whether value, NULL for none, switches a variable of Claude Code's on. */
int is_switched_on(const char *value);

/** Whether Claude Code is in bare mode (own_login.h), by the arguments of session or by settled, environment_with_logins_of. */
int is_bare_mode(const claude_session *session, const cJSON *settled);

/** Whether Claude Code gets a key from a helper under layers, in bare mode from that of `--settings` alone. */
int has_key_helper(const cJSON *layers, int is_bare);

/** The one of layers whose helper that is, borrowed; NULL for none. */
const cJSON *key_helper_layer(const cJSON *layers, int is_bare);

/**
 * The first of layers with a key, a token or a helper that gives a key, borrowed; NULL for none.
 *
 * @implNote It counts also where Claude Code may not go by it, for whoever must be sure that no such login is sent.
 */
const cJSON *login_layer(const cJSON *layers);

/** The one of layers that has Claude Code left without a token, borrowed; NULL for none. */
const cJSON *token_emptying_layer(const cJSON *layers);

#endif
