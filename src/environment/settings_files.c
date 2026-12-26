#include "environment/settings_files.h"

#include <string.h>

#include "claude.h"
#include "program/environment.h"
#include "spisor/allocation.h"
#include "spisor/file.h"
#include "spisor/path.h"
#include "system.h"
#include "text.h"

#define GIT_FOLDER ".git"
#define GIT_FOLDER_LINE "gitdir: "
#define GIT_SHARED_FOLDER_FILE "commondir"

static char *joined_path(const char *folder, const char *name) {
    const char *segments[2] = {folder, name};
    return spisor_path_join(IS_WINDOWS, segments, 2);
}

/** name in folder, or name itself where it is absolute. */
static char *path_from(const char *folder, const char *name) {
    return spisor_path_is_absolute(IS_WINDOWS, name) ? spisor_memory_duplicate_text(name) : joined_path(folder, name);
}

/** Adds folder's file; 0 when memory runs out. */
static int add_file(cJSON *files, const char *folder, const char *name) {
    char *path = joined_path(folder, name);
    int is_added = path != NULL && add_text_to(files, path);
    spisor_memory_release(path);
    return is_added;
}

static int add_users_file(cJSON *files, const cJSON *environment) {
    const char *configured = filled_text(spisor_program_variable(environment, CLAUDE_HOME_VARIABLE));
    const char *user = spisor_program_user_home(environment);
    if (configured != NULL) {
        return add_file(files, configured, CLAUDE_SETTINGS_FILE);
    }
    return user == NULL || add_file(files, user, CLAUDE_HOME_FOLDER "/" CLAUDE_SETTINGS_FILE);
}

/** The first line of folder's file, freed; NULL for none, or with *is_out_of_memory set to 1. */
static char *first_line(const char *folder, const char *name, int *is_out_of_memory) {
    size_t length = 0;
    spisor_read_outcome outcome = SPISOR_READ_FAILED;
    char *path = joined_path(folder, name);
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
    char *expected = joined_path(folder, GIT_FOLDER);
    char *joined = joined_path(path, ".");
    int is_its = expected != NULL && joined != NULL && strcmp(expected, joined) == 0;
    *is_out_of_memory |= expected == NULL || joined == NULL;
    spisor_memory_release(joined);
    spisor_memory_release(expected);
    return is_its;
}

/** The checkout beside the git folder common, freed; NULL when there is none, or as first_line. */
static char *checkout_beside(const char *common, int *is_out_of_memory) {
    char *checkout = joined_path(common, "..");
    *is_out_of_memory |= checkout == NULL;
    if (checkout == NULL || is_git_folder_of(checkout, common, is_out_of_memory)) {
        return checkout;
    }
    spisor_memory_release(checkout);
    return NULL;
}

/** The checkout the user's own file for the one at root lies in, freed; NULL when there is none, or as first_line. */
static char *keeping_checkout(const char *root, int *is_out_of_memory) {
    char *own = folder_elsewhere(root, is_out_of_memory);
    char *shared = own == NULL ? NULL : first_line(own, GIT_SHARED_FOLDER_FILE, is_out_of_memory);
    if (shared == NULL) {
        char *checkout = joined_path(root, ".");
        *is_out_of_memory |= checkout == NULL;
        spisor_memory_release(own);
        return checkout;
    }
    char *common = path_from(own, shared);
    char *checkout = common == NULL ? NULL : checkout_beside(common, is_out_of_memory);
    *is_out_of_memory |= common == NULL;
    spisor_memory_release(common);
    spisor_memory_release(shared);
    spisor_memory_release(own);
    return checkout;
}

static int is_root(const char *folder, int *is_out_of_memory) {
    char *path = joined_path(folder, GIT_FOLDER);
    spisor_file_presence presence = path == NULL ? SPISOR_FILE_OUT_OF_MEMORY : spisor_probe_file(path);
    *is_out_of_memory |= presence == SPISOR_FILE_OUT_OF_MEMORY;
    spisor_memory_release(path);
    return presence == SPISOR_FILE_PRESENT;
}

/** The root of the checkout folder is in, freed; NULL when it is in none, or as first_line. */
static char *checkout_root(const char *folder, int *is_out_of_memory) {
    char *at = joined_path(folder, ".");
    while (at != NULL && !is_root(at, is_out_of_memory) && !*is_out_of_memory) {
        char *above = joined_path(at, "..");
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

/** Whether folder, as spisor_path_join answers one, is the user's own. */
static int is_users_folder(const cJSON *environment, const char *folder, int *is_out_of_memory) {
    const char *user = spisor_program_user_home(environment);
    char *joined = user == NULL ? NULL : joined_path(user, ".");
    int is_users = joined != NULL && strcmp(folder, joined) == 0;
    *is_out_of_memory |= user != NULL && joined == NULL;
    spisor_memory_release(joined);
    return is_users;
}

/** @implNote Claude Code keeps none at a root that is the user's own folder, whose `.claude` is no project's. */
static int add_repositorys_file(cJSON *files, const cJSON *environment, const char *folder) {
    int is_out_of_memory = 0;
    char *root = checkout_root(folder, &is_out_of_memory);
    char *checkout = root == NULL ? NULL : keeping_checkout(root, &is_out_of_memory);
    int is_kept = checkout != NULL && !is_users_folder(environment, checkout, &is_out_of_memory);
    int is_added = !is_out_of_memory &&
                   (!is_kept || add_file(files, checkout, CLAUDE_HOME_FOLDER "/" CLAUDE_LOCAL_SETTINGS_FILE));
    spisor_memory_release(checkout);
    spisor_memory_release(root);
    return is_added;
}

cJSON *claude_settings_files(const cJSON *environment, const char *folder, int sources, int reads_repository) {
    cJSON *files = cJSON_CreateArray();
    int is_local = (sources & LOCAL_SETTINGS) != 0;
    if (files == NULL || ((sources & USERS_SETTINGS) != 0 && !add_users_file(files, environment)) ||
        ((sources & PROJECTS_SETTINGS) != 0 && !add_file(files, folder, CLAUDE_HOME_FOLDER "/" CLAUDE_SETTINGS_FILE)) ||
        (is_local && !add_file(files, folder, CLAUDE_HOME_FOLDER "/" CLAUDE_LOCAL_SETTINGS_FILE)) ||
        (is_local && reads_repository && !add_repositorys_file(files, environment, folder))) {
        cJSON_Delete(files);
        return NULL;
    }
    return files;
}
