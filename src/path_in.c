#include "path_in.h"

#include "spisor/path.h"
#include "system.h"

char *path_in(const char *folder, const char *name) {
    const char *segments[2] = {folder, name};
    return spisor_path_join(IS_WINDOWS, segments, 2);
}
