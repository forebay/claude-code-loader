#ifndef HOOK_INPUT_H
#define HOOK_INPUT_H

/**
 * What stands on standard input, up to 256 KiB, NUL-terminated and freed by the caller: all of it, or what came until
 * milliseconds passed without an end. NULL for a terminal, for none and when memory runs out.
 */
char *hook_input(int milliseconds);

#endif
