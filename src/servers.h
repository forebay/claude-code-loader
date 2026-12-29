#ifndef SERVERS_H
#define SERVERS_H

#include "environment/session.h"
#include "program/asker.h"

/**
 * The MCP servers the user added for a session as `session` starts it, read from Claude Code's files without starting any:
 * {servers, unreadable, refusal}. `servers` is an array of {id, name, scope, kind, address, state, canSignIn,
 * signInRefusal}. `scope` is `local`, `project` or `user`; of one name only the server Claude Code takes is there. `kind`
 * is `stdio`, `http`, `sse` or what else its type says. `state` is `on`, `disabled`, `rejected`, `waits-for-approval` or
 * `not-known`. `canSignIn` is whether server_sign_in has a command for it with the Claude Code at `binary`, which it has
 * not for one that runs on this computer, nor for one Claude Code would not find by its name. Of the latter
 * `signInRefusal`, null else, says so, a {message, fix}.
 * `unreadable` names each file of servers that is there and cannot be read as JSON.
 *
 * Arguments, variables and headers hold keys, and so does the address of many a server, so none of them is in it:
 * `address` is the host of an address without the path, or says that it has a variable in it or cannot be read, and of a
 * command the name of its program and nothing of an argument, empty when it is not sure where that ends. The servers of
 * plugins and of the user's account are in no file, so only a check names them.
 *
 * `id` is the name as the file has it, by which a server is approved and found in the answer of a check. What cannot be seen
 * in `name`, `kind` and `address` stands there as its number (visible_text.h), so two servers may be shown by one `name`.
 *
 * An approval in the user's settings, in `--settings` or in what an organization manages counts for every project, one in the
 * project's `settings.json` once the user trusts the folder the project is filed under (checkout.h), and one in its
 * `settings.local.json` or in what Claude Code keeps of the project also once a folder between is trusted. A rejection
 * counts from anywhere. What settings_layers.h leaves unread of what an organization manages is not read here either.
 *
 * When settings cannot be read, `refusal` says which and what to do, null otherwise, and each server of the project is
 * `not-known`.
 *
 * *entries, freed by the caller, is of the same servers {id, scope, state, entry}, `entry` being all the file has of one with
 * its keys: it tells whether an entry is still the one it was, and is never shown. NULL where `entries` is.
 *
 * NULL with *refusal set when Claude Code's folder is not known, and with it NULL when memory runs out.
 */
cJSON *claude_servers(const claude_session *session, const char *binary, cJSON **entries, cJSON **refusal);

/**
 * Has Claude Code start and reach each server, for an array of {id, name, state, why}, its plugins' and account's too.
 * `state` is `connected`, `needs-sign-in`, `failed`, `disabled`, `rejected`, `blocked`, `waits-for-approval` or
 * `not-checked`, null for one this loader does not know. `why` says in words what a failed one failed at, null when this
 * loader does not know it. `id` and `name` are as in claude_servers. What Claude Code says of a server holds its keys, so
 * none of its words is handed on. One that needs a sign-in may be in no file, so whether it can be offered is asked of
 * server_sign_in.
 */
extern const spisor_program_question CLAUDE_SERVER_CHECK;

#endif
