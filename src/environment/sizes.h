#ifndef ENVIRONMENT_SIZES_H
#define ENVIRONMENT_SIZES_H

#include "cJSON.h"

/**
 * The sizes of the models loader_id met at earlier starts, as model_sizes takes them, from
 * `<cache>/hosts/<loader id>/sizes.json`; an empty object for none or a file that cannot be read, NULL when memory
 * runs out.
 */
cJSON *known_sizes(const char *cache, const char *loader_id);

/** Writes them back whole. A file that cannot be written is left as it is, since the next start asks again. */
void keep_sizes(const char *cache, const char *loader_id, const cJSON *known);

#endif
