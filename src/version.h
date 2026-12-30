#ifndef VERSION_H
#define VERSION_H

#include "program/asker.h"

/** Asks for {version, isSupported}: the version as Claude Code writes it, and whether claude_is_supported takes it. */
extern const spisor_program_question CLAUDE_VERSION_QUESTION;

/** Whether version, three numbers with dots between, is CLAUDE_LOWEST_VERSION or later; 0 for any other text. */
int claude_is_supported(const char *version);

#endif
