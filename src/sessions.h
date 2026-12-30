#ifndef SESSIONS_H
#define SESSIONS_H

#include "program/asker.h"

/**
 * Asks for the sessions Claude Code knows of now, those that run and the finished ones in the background, as an array of
 * {id, name, folder, isBackground, state, waitsFor, startedAt, open}, in Claude Code's order. `id` is what
 * `claude --resume` takes. `state` is `busy`, `waiting`, `idle`, `done`, `failed` or `stopped`, null for one this
 * loader does not know. `waitsFor` says in words what a waiting one wants of the user, null when it is not told or does not
 * wait. `startedAt` is in milliseconds since 1970. `open` holds the words after `claude` that bring the session into this
 * terminal, null for one open in another terminal, which nothing can bring here. What Claude Code does not say is null.
 */
extern const spisor_program_question CLAUDE_SESSIONS_QUESTION;

/**
 * Those of `seen`, what sessions_seen answers, that are not among `open`, the answer to the question or NULL for none,
 * each with `open`, the words that take it up again; NULL when memory runs out. It is started in the session's `folder`.
 *
 * @implNote Claude Code 2.1.358 takes the id up from any folder, but the session then works in that one and no longer in
 * its own.
 */
cJSON *earlier_sessions(const cJSON *seen, const cJSON *open);

#endif
