#ifndef LOGIN_H
#define LOGIN_H

#include "ask.h"

/**
 * Asks for {isThere, method, provider, endsAt, folder, signIn}: whether Claude Code has a login of its own, how it was
 * made, for whom, and the last day it may hold until, as Claude Code writes them, each null when it does not say; the
 * folder of its settings; and the words after `claude` that sign in, for the terminal handed over.
 *
 * A login that is there may still be refused: Claude Code calls an invented token a login too, so a page never says that
 * it works. It is asked when the page opens and when the user wants it, never by a clock, since each time Claude Code
 * asks its vendor and writes its state file.
 */
extern const claude_question CLAUDE_LOGIN_QUESTION;

#endif
