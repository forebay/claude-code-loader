#ifndef PAGES_SERVER_ROWS_H
#define PAGES_SERVER_ROWS_H

#include "pages/own.h"

/** @file The MCP servers as rows, which their page, that of one server and the home page tell. */

#define SERVER_PAGE "servers/one"
#define CHECK_SERVERS_PAGE "servers/check"

/**
 * The servers of the files, with what a check says of those that are still the entries that were checked, and those only a
 * check knows, as an array of {id, name, address, added, state, why, canSignIn, signInRefusal}, freed by the caller; NULL
 * when memory runs out. `added` says in words by whom, `state` is one of servers.h or `asking` while a check runs; the rest
 * is as there.
 */
cJSON *shown_servers(const claude_pages *pages);

/** The id of the row of server, an item of shown_servers; NULL for one no key can name, since another has its id. */
const char *server_row(page_texts *texts, const cJSON *server);

/** The server of servers row stands for, NULL for none. */
const cJSON *server_of_row(const cJSON *servers, const char *row);

terminal_cell server_standing(const cJSON *server);

/** What more there is to say of how server stands: why it failed, why no sign-in is possible, what happens to it next. */
const char *server_about(page_texts *texts, const cJSON *server);

/** Remembers the entries of the files as those a check now begins with; 0 when memory runs out. */
int remember_checked_servers(claude_pages *pages);

/** Whether the servers were checked and no check runs or failed since. */
int are_servers_checked(const claude_pages *pages);

int are_servers_being_checked(const claude_pages *pages);

/** `5 added, 1 to approve`. */
terminal_cell servers_said(const claude_pages *pages, page_texts *texts);

#endif
