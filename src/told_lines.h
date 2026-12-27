#ifndef TOLD_LINES_H
#define TOLD_LINES_H

/**
 * What the launch told the user, an array of texts as JSON, for the hook that tells it once Claude Code has drawn over the
 * terminal. Nobody else reads it, and a launch inside this one goes without (users_environment.h).
 */
#define TOLD_LINES_VARIABLE "CLAUDE_CODE_LOADER_TOLD"

#endif
