#ifndef CURRENT_FOLDER_H
#define CURRENT_FOLDER_H

#include "cJSON.h"

/**
 * The folder this program was started in, absolute and freed; NULL with *refusal set when it is gone, or with it NULL when
 * memory runs out.
 */
char *current_folder(cJSON **refusal);

#endif
