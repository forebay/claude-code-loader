#ifndef HOOK_LIMIT_H
#define HOOK_LIMIT_H

/**
 * Ends this process with 0, wherever it is, unless it has ended by itself within milliseconds. Whoever started it is told
 * nothing. A file it writes is written whole or not at all, and a lock it holds is released by the system.
 */
void end_silently_after(int milliseconds);

#endif
