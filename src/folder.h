#ifndef FOLDER_H
#define FOLDER_H

/** Whether path is a folder, or a link to one; 0 with *out_of_memory set when memory runs out. */
int is_folder(const char *path, int *out_of_memory);

#endif
