#include "checkout.h"

#include <string.h>

#include "path_in.h"
#include "spisor/allocation.h"
#include "spisor/file.h"
#include "spisor/path.h"
#include "system.h"

#define GIT_FOLDER ".git"
#define GIT_FOLDER_LINE "gitdir: "
#define GIT_SHARED_FOLDER_FILE "commondir"

/** name in folder, or name itself where it is absolute. */
static char *path_from(const char *folder, const char *name) {
    return spisor_path_is_absolute(IS_WINDOWS, name) ? spisor_memory_duplicate_text(name) : path_in(folder, name);
}

/** The first line of folder's file, freed; NULL for none, or with *is_out_of_memory set to 1. */
static char *first_line(const char *folder, const char *name, int *is_out_of_memory) {
    size_t length = 0;
    spisor_read_outcome outcome = SPISOR_READ_FAILED;
    char *path = path_in(folder, name);
    char *line = path == NULL ? NULL : (char *)spisor_read_file_reporting(path, &length, &outcome);
    *is_out_of_memory |= path == NULL || outcome == SPISOR_READ_OUT_OF_MEMORY;
    if (line != NULL) {
        line[strcspn(line, "\r\n")] = '\0';
    }
    spisor_memory_release(path);
    return line;
}

/** The folder git keeps the checkout at root in when that is not in root, freed; NULL as first_line. */
static char *folder_elsewhere(const char *root, int *is_out_of_memory) {
    char *line = first_line(root, GIT_FOLDER, is_out_of_memory);
    int names_one = line != NULL && strncmp(line, GIT_FOLDER_LINE, strlen(GIT_FOLDER_LINE)) == 0;
    char *folder = names_one ? path_from(root, line + strlen(GIT_FOLDER_LINE)) : NULL;
    *is_out_of_memory |= names_one && folder == NULL;
    spisor_memory_release(line);
    return folder;
}

/** Whether path, whatever its spelling, is folder's own `.git`; *is_out_of_memory as first_line. */
static int is_git_folder_of(const char *folder, const char *path, int *is_out_of_memory) {
    char *expected = path_in(folder, GIT_FOLDER);
    char *joined = path_in(path, ".");
    int is_its = expected != NULL && joined != NULL && strcmp(expected, joined) == 0;
    *is_out_of_memory |= expected == NULL || joined == NULL;
    spisor_memory_release(joined);
    spisor_memory_release(expected);
    return is_its;
}

/** The checkout beside the git folder common, freed; NULL when there is none, or as first_line. */
static char *checkout_beside(const char *common, int *is_out_of_memory) {
    char *checkout = path_in(common, "..");
    *is_out_of_memory |= checkout == NULL;
    if (checkout == NULL || is_git_folder_of(checkout, common, is_out_of_memory)) {
        return checkout;
    }
    spisor_memory_release(checkout);
    return NULL;
}

/** The git folder the worktree at root shares with others, freed; NULL when root is no worktree, or as first_line. */
static char *shared_git_folder(const char *root, int *is_out_of_memory) {
    char *own = folder_elsewhere(root, is_out_of_memory);
    char *shared = own == NULL ? NULL : first_line(own, GIT_SHARED_FOLDER_FILE, is_out_of_memory);
    char *common = shared == NULL ? NULL : path_from(own, shared);
    *is_out_of_memory |= shared != NULL && common == NULL;
    spisor_memory_release(shared);
    spisor_memory_release(own);
    return common;
}

/** path_in, NULL with *is_out_of_memory set to 1, also when it was set before. */
static char *path_unless_failed(const char *folder, const char *name, int *is_out_of_memory) {
    char *path = *is_out_of_memory ? NULL : path_in(folder, name);
    *is_out_of_memory |= path == NULL;
    return path;
}

char *keeping_checkout(const char *root, int *is_out_of_memory) {
    char *common = shared_git_folder(root, is_out_of_memory);
    char *checkout = common == NULL ? path_unless_failed(root, ".", is_out_of_memory)
                                    : checkout_beside(common, is_out_of_memory);
    spisor_memory_release(common);
    return checkout;
}

static int is_root(const char *folder, int *is_out_of_memory) {
    char *path = path_in(folder, GIT_FOLDER);
    spisor_file_presence presence = path == NULL ? SPISOR_FILE_OUT_OF_MEMORY : spisor_probe_file(path);
    *is_out_of_memory |= presence == SPISOR_FILE_OUT_OF_MEMORY;
    spisor_memory_release(path);
    return presence == SPISOR_FILE_PRESENT;
}

char *checkout_root(const char *folder, int *is_out_of_memory) {
    char *at = path_in(folder, ".");
    while (at != NULL && !is_root(at, is_out_of_memory) && !*is_out_of_memory) {
        char *above = path_in(at, "..");
        int is_top = above != NULL && strcmp(above, at) == 0;
        spisor_memory_release(at);
        if (is_top) {
            spisor_memory_release(above);
            return NULL;
        }
        at = above;
    }
    *is_out_of_memory |= at == NULL;
    return at;
}

/** The folder Claude Code files the checkout at root under, freed; NULL as first_line. */
static char *filed_checkout(const char *root, int *is_out_of_memory) {
    char *checkout = keeping_checkout(root, is_out_of_memory);
    if (checkout != NULL || *is_out_of_memory) {
        return checkout;
    }
    char *common = shared_git_folder(root, is_out_of_memory);
    char *filed = common == NULL ? NULL : path_unless_failed(common, ".", is_out_of_memory);
    spisor_memory_release(common);
    return filed;
}

char *claude_project_folder(const char *folder) {
    int is_out_of_memory = 0;
    char *root = checkout_root(folder, &is_out_of_memory);
    char *filed = is_out_of_memory ? NULL : root == NULL ? path_in(folder, ".") : filed_checkout(root, &is_out_of_memory);
    spisor_memory_release(root);
    return filed;
}
