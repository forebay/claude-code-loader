#ifndef HOOK_H
#define HOOK_H

/**
 * Does what a hook of Claude Code's started this program for, given what followed HOOK_WORD on the command line: at the
 * start of a session it puts the session in our record, and after a launch it has Claude Code show what that told the user
 * (told_at_launch.h). Claude Code waits for a hook and shows what it says, so this says nothing else, waits a second at most
 * for what Claude Code tells it, and leaves out whatever does not succeed. Two seconds after it began it ends the process
 * with 0, whatever it is at.
 */
void claude_hook(int count, char **arguments);

#endif
