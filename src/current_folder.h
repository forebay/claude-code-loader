#ifndef CURRENT_FOLDER_H
#define CURRENT_FOLDER_H

#include "cJSON.h"

/**
 * The folder this program was started in, absolute and freed; NULL with *refusal set when it is gone, or with it NULL when
 * memory runs out.
 */
char *current_folder(cJSON **refusal);

/** Has this process go into folder: 1, or 0 with *refusal set when it is gone or may not be entered, or with it NULL as above. */
int enter_folder(const char *folder, cJSON **refusal);

#endif
