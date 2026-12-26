#ifndef ENVIRONMENT_SETTINGS_LAYERS_H
#define ENVIRONMENT_SETTINGS_LAYERS_H

#include "cJSON.h"
#include "environment/session.h"

/**
 * The logins and the `env` of every settings Claude Code started for session reads, the one that wins last: the user's file,
 * the project's two (settings_files.h), each `--settings` argument, a file or JSON itself, and what an organization manages
 * (managed_settings.h). An array of {name, isThere, isPassedOver, hasKeyHelper, env}: `name` is what the user is told
 * it is, `hasKeyHelper` whether it names a helper that gives a key, null when it leaves that to those before it, `env` its
 * variables as the texts Claude Code makes of them, and `isPassedOver` says that Claude Code does not read it, since
 * a later `--settings`, or for the user's part of the registry anything else an organization manages, stands in its place.
 * NULL with *refusal set, naming it, when one that is there cannot be read, since Claude Code reads some that this program
 * does not, and with it NULL when memory runs out.
 *
 * @implNote Measured with Claude Code 2.1.358 on Linux. A `--settings` is read wherever it stands among the arguments:
 * what a word behind `--` is depends on the arguments before it, and a start refused over one is mended by the user, a
 * token at another address is not. Not read here are the settings an organization hands out from a server or in a
 * configuration profile of macOS.
 */
cJSON *claude_settings_layers(const claude_session *session, cJSON **refusal);

/** A copy of environment with the logins as Claude Code has them once layers are set over it; NULL when memory runs out. */
cJSON *environment_with_logins_of(const cJSON *environment, const cJSON *layers);

/** Whether Claude Code gets a key from a helper under layers. */
int has_key_helper(const cJSON *layers);

/** The name of the one of layers that has Claude Code left without a token, borrowed from it; NULL for none. */
const char *token_emptied_by(const cJSON *layers);

#endif
