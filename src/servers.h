#ifndef SERVERS_H
#define SERVERS_H

#include "ask.h"

/**
 * The MCP servers the user added for a session in the place's folder, read from Claude Code's files without starting any:
 * {servers, unreadable}. `servers` is an array of {name, scope, kind, address, state, signIn}. `scope` is `local`,
 * `project` or `user`; of one name only the server Claude Code takes is there. `kind` is `stdio`, `http`, `sse` or what
 * else its type says. `state` is `on`, `disabled`, `rejected` or `waits-for-approval`. `signIn` holds the words after
 * `claude` that sign in to it, null for one that runs on this computer. `unreadable` names each file that is there and
 * cannot be read as JSON.
 *
 * Arguments, variables and headers hold keys, and so does the address of many a server, so none of them is in it:
 * `address` is the host of an address without the path, or says that it has a variable in it or cannot be read, and of a
 * command the name of its program and nothing of an argument, empty when it is not sure where that ends. The servers of plugins and of the
 * user's account are in no file, so only a check names them.
 *
 * An approval in the user's settings counts for every project, one in the project's `settings.json` once the user trusts the
 * folder the project is filed under (checkout.h), and one in its `settings.local.json` or in what Claude Code keeps of the
 * project also once a folder between is trusted; a rejection counts from anywhere. What an organization
 * manages and what a `--settings` argument says of servers is not read here.
 *
 * NULL with *refusal set when Claude Code's folder is not known, and with it NULL when memory runs out.
 */
cJSON *claude_servers(const claude_place *place, cJSON **refusal);

/**
 * Has Claude Code start and reach each server, for an array of {name, state, why}, its plugins' and account's too.
 * `state` is `connected`, `needs-sign-in`, `failed`, `disabled`, `rejected`, `blocked`, `waits-for-approval` or
 * `not-checked`, null for one this loader does not know. `why` says in words what a failed one failed at, null when this
 * loader does not know it. What Claude Code says of a server holds its keys, so none of its words is handed on.
 */
extern const claude_question CLAUDE_SERVER_CHECK;

#endif
