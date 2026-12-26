#include "checkout.h"

#include <string.h>

#include "spisor/allocation.h"
#include "spisor/file.h"
#include "spisor/path.h"
#include "system.h"

#define GIT_NAME ".git"
#define WORKTREE_MARK "/.git/worktrees/"

static char *path_of(const char *folder, const char *name) {
    const char *segments[2] = {folder, name};
    return spisor_path_join(IS_WINDOWS, segments, 2);
}

/** Cuts text, a worktree's .git, behind the main checkout it names and answers that; NULL when it names none. */
static const char *main_checkout(char *text) {
    static const char LEAD[] = "gitdir: ";
    for (char *at = text; *at != '\0'; at++) {
        *at = IS_WINDOWS && *at == '\\' ? '/' : *at;
    }
    char *mark = strncmp(text, LEAD, sizeof LEAD - 1) == 0 ? strstr(text, WORKTREE_MARK) : NULL;
    if (mark == NULL) {
        return NULL;
    }
    *mark = '\0';
    return text + sizeof LEAD - 1;
}

/** The checkout at folder, whose .git is at path, freed; NULL when memory runs out. */
static char *checkout_at(const char *folder, const char *path) {
    size_t length = 0;
    spisor_read_outcome outcome;
    char *text = (char *)spisor_read_file_reporting(path, &length, &outcome);
    const char *checkout = text == NULL ? NULL : main_checkout(text);
    char *found = outcome == SPISOR_READ_OUT_OF_MEMORY ? NULL : path_of(checkout == NULL ? folder : checkout, ".");
    spisor_memory_release(text);
    return found;
}

typedef enum search_state { SEARCH_FOUND, SEARCH_GOES_ON, SEARCH_OUT_OF_MEMORY } search_state;

/** Looks for a checkout at folder, *found set to it, freed. */
static search_state look_at(const char *folder, char **found) {
    char *git = path_of(folder, GIT_NAME);
    spisor_file_presence presence = git == NULL ? SPISOR_FILE_OUT_OF_MEMORY : spisor_probe_file(git);
    *found = presence == SPISOR_FILE_PRESENT ? checkout_at(folder, git) : NULL;
    spisor_memory_release(git);
    if (presence == SPISOR_FILE_PRESENT) {
        return *found == NULL ? SEARCH_OUT_OF_MEMORY : SEARCH_FOUND;
    }
    return presence == SPISOR_FILE_OUT_OF_MEMORY ? SEARCH_OUT_OF_MEMORY : SEARCH_GOES_ON;
}

char *claude_project_folder(const char *folder) {
    char *at = path_of(folder, ".");
    char *found = NULL;
    search_state state = SEARCH_GOES_ON;
    while (at != NULL && (state = look_at(at, &found)) == SEARCH_GOES_ON) {
        char *above = path_of(at, "..");
        int is_top = above != NULL && strcmp(above, at) == 0;
        spisor_memory_release(at);
        at = above;
        if (is_top) {
            break;
        }
    }
    int is_outside = at != NULL && state == SEARCH_GOES_ON;
    spisor_memory_release(at);
    return is_outside ? path_of(folder, ".") : found;
}
