#include "environment/settings_files.h"

#include <string.h>

#include "checkout.h"
#include "claude.h"
#include "path_in.h"
#include "program/environment.h"
#include "spisor/allocation.h"
#include "text.h"

/** Adds folder's file; 0 when memory runs out. */
static int add_file(cJSON *files, const char *folder, const char *name) {
    char *path = path_in(folder, name);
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

/** Whether folder, as spisor_path_join answers one, is the user's own. */
static int is_users_folder(const cJSON *environment, const char *folder, int *is_out_of_memory) {
    const char *user = spisor_program_user_home(environment);
    char *joined = user == NULL ? NULL : path_in(user, ".");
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
