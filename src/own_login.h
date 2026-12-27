#ifndef OWN_LOGIN_H
#define OWN_LOGIN_H

#include "cJSON.h"

/**
 * Whether Claude Code, started in environment, has a login of its own: a variable that holds one, a token in
 * ANTHROPIC_AUTH_TOKEN that is not placeholder, or what it keeps on disk, a key or an account in its state file. An account
 * is none once Claude Code emptied its tokens, as it does when a renewal is refused, which takes a file that says so: a
 * file that is missing, cannot be read or says anything else leaves the account a login. No token is kept or shown. Sets
 * *is_out_of_memory to 1 when memory runs out.
 *
 * @implNote On a Mac Claude Code asks the keychain first, so the file of the tokens says nothing there.
 */
int has_own_login(const cJSON *environment, const char *placeholder, int is_on_mac, int *is_out_of_memory);

/**
 * Whether Claude Code has a login of its own in bare mode, where it reads no account and no login token.
 *
 * @implNote Measured with Claude Code 2.1.358, with `--bare` and with CLAUDE_CODE_SIMPLE.
 */
int has_bare_login(const cJSON *environment, const char *placeholder);

/** Whether what Claude Code keeps on disk is an account, by the rules of has_own_login. */
int has_kept_account(const cJSON *environment, int is_on_mac, int *is_out_of_memory);

/** Whether Claude Code keeps an API key in its state file. Sets *is_out_of_memory to 1 when memory runs out. */
int has_kept_key(const cJSON *environment, int *is_out_of_memory);

/**
 * Sets *path to the file Claude Code keeps its state in, freed by the caller, NULL when no folder for it is known; 0 when
 * memory runs out.
 *
 * @implNote Measured with Claude Code 2.1.358: a CLAUDE_CONFIG_DIR of blanks alone is a folder, and only an empty one is none. It
 * goes by CLAUDE_OLDER_STATE_FILE alone where that is a file of any byte, a blank or half a JSON too, and reads no other then.
 * One that cannot be read counts as well, since Claude Code may read it a moment later.
 */
int claude_state_file(const cJSON *environment, char **path);

/** Whether path, one of claude_state_file, is CLAUDE_OLDER_STATE_FILE, which Claude Code does not start with when it is broken. */
int is_older_state_file(const char *path);

#endif
