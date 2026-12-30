#ifndef SESSION_FILE_H
#define SESSION_FILE_H

#include "cJSON.h"

/** A file for one session of Claude Code that only the user may read, held as long as this process lives. */
typedef struct session_file session_file;

/** The folder of these files below state, the state folder of spisor, freed; NULL when memory runs out. */
char *session_files_folder(const char *state);

/**
 * Writes text to a file of a name that says nothing in folder, which is made if need be, and removes what processes that
 * live no more left there, but for what the process its writer started still reads (session_file_hold_for) and what a
 * background session in the folder its writer gave for jobs still names, NULL for no such folder (background_jobs.h). NULL with *refusal set when it cannot be written, and with it NULL when memory runs out.
 *
 * @implNote A lock beside the file says that its process lives, since the system lets go of one however a process ends.
 */
session_file *session_file_write(const char *folder, const char *jobs, const char *text, cJSON **refusal);

/** Its path, the file's own. */
const char *session_file_path(const session_file *file);

/**
 * Has file stay as long as the process pid lives, also once this one was killed; for want of memory or room it does not.
 *
 * @implNote Its start is noted with it, or a process that is given the id later would keep the file for ever. Where that
 * cannot be told the id alone counts, since a file kept too long is better than a living window without its settings.
 */
void session_file_hold_for(const session_file *file, double pid);

/**
 * Frees file, nothing for NULL, and removes it from the disk unless a background session still names it, which is answered:
 * the start after that session is gone removes it then.
 */
int session_file_end(session_file *file);

/** Whether text names a file of folder whose process lives no more; 0 as well when that cannot be told. */
int names_left_session_file(const char *folder, const char *text);

#endif
