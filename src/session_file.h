#ifndef SESSION_FILE_H
#define SESSION_FILE_H

#include "cJSON.h"

/** A file for one session of Claude Code that only the user may read, held as long as this process lives. */
typedef struct session_file session_file;

/**
 * Writes text to a file of a name that says nothing in folder, which is made if need be, and removes what processes that
 * live no more left there. NULL with *refusal set when it cannot be written, and with it NULL when memory runs out.
 *
 * @implNote A lock beside the file says that its process lives, since the system lets go of one however a process ends.
 */
session_file *session_file_write(const char *folder, const char *text, cJSON **refusal);

/** Its path, the file's own. */
const char *session_file_path(const session_file *file);

/** Removes the file and frees it; nothing for NULL. */
void session_file_end(session_file *file);

#endif
