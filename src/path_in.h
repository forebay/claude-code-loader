#ifndef PATH_IN_H
#define PATH_IN_H

/** name in folder as this system writes a path, freed by the caller; NULL when memory runs out. */
char *path_in(const char *folder, const char *name);

#endif
