#ifndef LOGIN_METHOD_H
#define LOGIN_METHOD_H

#include "cJSON.h"
#include "environment/session.h"

/** @file What Claude Code signs in with, of which a Claude login is only one. */

typedef enum login_kind {
    LOGIN_NONE,
    LOGIN_CLAUDE,
    /** ANTHROPIC_AUTH_TOKEN, which any service may have given out. */
    LOGIN_TOKEN,
    LOGIN_KEY,
    LOGIN_KEY_HELPER,
    /** Another service is asked in place of Anthropic, past the front door. */
    LOGIN_OTHER_SERVICE,
    LOGIN_UNKNOWN_METHOD
} login_kind;

typedef struct login_method {
    login_kind kind;
    /** What Claude Code calls the service or the method, NULL where it does not say; not yet fit to be shown. */
    const char *name;
    /** What sets it, NULL where that is not known: as add_setter (settings_layers.h) says, with `isProjects` for the files
     * of the folder, or `isKept` for a key Claude Code keeps itself. */
    const cJSON *setter;
} login_method;

/**
 * What the files and the environment set for Claude Code to sign in with once layers, NULL where they cannot be read, are
 * set over session, for login_method_of. Freed by the caller; NULL when memory runs out.
 */
cJSON *login_methods_set(const claude_session *session, const cJSON *layers, int has_own_login);

/**
 * What a start of `cc` in this folder has Claude Code sign in with, borrowed from both: by answer, of CLAUDE_LOGIN_QUESTION,
 * and by set, of login_methods_set, while that is NULL and where the folder's settings set what it leaves out.
 *
 * @implNote Measured with Claude Code 2.1.358: ANTHROPIC_AUTH_TOKEN goes first, then a helper, a key or login token in a
 * variable, a login, a kept key. Its answer counts no variable of the folder's settings, though a session there goes by them,
 * and is `oauth_token` for ANTHROPIC_AUTH_TOKEN and for a login token alike. That a key goes before a login token is by its
 * documentation.
 */
login_method login_method_of(const cJSON *set, const cJSON *answer);

#endif
