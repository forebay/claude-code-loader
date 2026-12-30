#ifndef LOGIN_H
#define LOGIN_H

#include "program/asker.h"

/**
 * Asks for {isThere, method, provider, endsAt, folder, keySource, signIn}: whether Claude Code has a login of its own, how it was
 * made, for whom, and the last day it may hold until, as Claude Code writes them, each null when it does not say; the
 * folder of its settings; where a key is from; and the words after `claude` that sign in, for the terminal handed over.
 *
 * A login that is there may still be refused: Claude Code calls an invented token a login too, so a page never says that
 * it works. It is asked when the page opens and when the user wants it, never by a clock, since each time Claude Code
 * asks its vendor and writes its state file.
 * What it calls a login need be none of Claude: login_method.h tells them apart.
 *
 * @implNote Claude Code 2.1.358 on Linux calls a helper that gives a key a login, `api_key_helper`, whichever settings name
 * it and without running it, so has_key_helper is not asked besides.
 */
extern const spisor_program_question CLAUDE_LOGIN_QUESTION;

/**
 * spisor_program_ask of an asker of CLAUDE_LOGIN_QUESTION, but 0 with nothing asked unless application, what
 * application_state answers, is `usable`: an older version may know no `auth status`, or another one.
 */
int ask_login_of(spisor_program_asker *asker, const cJSON *application);

#endif
