#ifndef SERVER_SIGN_IN_H
#define SERVER_SIGN_IN_H

#include "cJSON.h"

/**
 * The command that signs in to the MCP server `id` with the Claude Code at `binary`, as {executable, arguments} for
 * cli_run_child in this terminal, without which Claude Code signs in to none. `id` is the name as a repository may have
 * written it, whatever is in it. NULL with *refusal set when it would not reach Claude Code as it stands or Claude Code finds
 * no server by it, or with it NULL when memory runs out.
 *
 * @implNote Claude Code 2.1.358 takes what stands behind `--` for a name, `--scope` and an empty one too. Only the command
 * shell of Windows, which a batch file needs, may act on a name; npm's own is started as the program it names.
 */
cJSON *server_sign_in(const char *binary, const cJSON *environment, const char *id, cJSON **refusal);

#endif
