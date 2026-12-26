#ifndef REAL_FOLDER_H
#define REAL_FOLDER_H

/**
 * The folder path leads to, absolute and without a link in it, as Claude Code goes by it; path itself where nothing is
 * there. Freed by the caller; NULL when memory runs out.
 *
 * @implNote On Windows the letters stay as they were typed, in which Claude Code 2.1.358 keeps them too, but for what stands
 * before the last link, which is written as the disk has it.
 */
char *real_folder(const char *path);

#endif
