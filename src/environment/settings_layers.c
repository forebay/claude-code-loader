#include "environment/settings_layers.h"

#include <ctype.h>
#include <string.h>

#include "claude.h"
#include "cli/refusal.h"
#include "environment/inner_claude.h"
#include "environment/layer_refusal.h"
#include "environment/managed_settings.h"
#include "environment/settings_arguments.h"
#include "environment/settings_files.h"
#include "folder_names.h"
#include "own_login.h"
#include "program/environment.h"
#include "settings_file.h"
#include "spisor/allocation.h"
#include "spisor/path.h"
#include "system.h"
#include "text.h"

#define UNREAD " cannot be read"
#define INVALID_JSON "it is not valid JSON; " CLAUDE_LABEL "'s own start message or a JSON checker shows the place"
#define READABLE_ARGUMENT                                                                                             \
    "hand " CLAUDE_SETTINGS_ARGUMENT " the name of a file you may read or whole JSON, or leave it out"

/** What a layer comes from, and whether what it says is what Claude Code goes by. */
typedef enum layer_kind {
    STATE_LAYER,
    USERS_FILE_LAYER,
    SHARED_FILE_LAYER,
    LOCAL_FILE_LAYER,
    ARGUMENT_LAYER,
    UNSURE_LAYER,
    BEHIND_LAYER,
    USER_POLICY_LAYER,
    MANAGED_FILE_LAYER,
    MACHINE_POLICY_LAYER
} layer_kind;

static int is_doubtful(layer_kind kind) {
    return kind == UNSURE_LAYER || kind == BEHIND_LAYER;
}

/** Where settings are from: `name` is what the user is told it is. */
typedef struct layer_origin {
    layer_kind kind;
    const char *name;
} layer_origin;

static cJSON *managed_source_refusal(const char *name, const char *said) {
    const char *message[] = {"Your organization manages " CLAUDE_LABEL " here, and ", name, said};
    return managed_refusal(message, 3, MANAGED_ASK);
}

/** @implNote Claude Code itself does not start either beside managed settings that are no JSON. */
static cJSON *invalid_refusal(const layer_origin *origin) {
    const char *message[] = {origin->name, UNREAD};
    return origin->kind >= USER_POLICY_LAYER ? managed_source_refusal(origin->name, " is not valid JSON")
                                             : cli_refusal(message, 2, INVALID_JSON);
}

static cJSON *unreadable_refusal(const layer_origin *origin) {
    const char *message[] = {origin->name, UNREAD};
    const char *settings_fix[] = {"make ", origin->name, " a file you may read, or remove it"};
    const char *state_fix[] = {"close what has ", origin->name, " open, or make it a file you may read, then try again"};
    if (origin->kind >= USER_POLICY_LAYER) {
        return managed_source_refusal(origin->name, UNREAD);
    }
    if (origin->kind > LOCAL_FILE_LAYER) {
        return cli_refusal(message, 2, READABLE_ARGUMENT);
    }
    char *way_out = spisor_joined_text(origin->kind == STATE_LAYER ? state_fix : settings_fix, 3);
    cJSON *refusal = way_out == NULL ? NULL : cli_refusal(message, 2, way_out);
    spisor_memory_release(way_out);
    return refusal;
}

static int is_managing(const char *name) {
    static const char *const MANAGING[] = CLAUDE_MANAGING_SETTINGS;
    for (size_t index = 0; index < sizeof MANAGING / sizeof *MANAGING; index++) {
        if (strcmp(MANAGING[index], name) == 0) {
            return 1;
        }
    }
    return 0;
}

/** Whether settings set anything of a policy, which has Claude Code go by them and by none that rank below them. */
static int is_policy(const cJSON *settings) {
    const cJSON *setting;
    if (!cJSON_IsObject(settings)) {
        return 0;
    }
    cJSON_ArrayForEach(setting, settings) {
        if (!cJSON_IsNull(setting) && !is_managing(setting->string)) {
            return 1;
        }
    }
    return 0;
}

/** Adds the text Claude Code makes of value, a list or an object being none; 0 when memory runs out. */
static int add_variable(cJSON *variables, const cJSON *value) {
    if (cJSON_IsArray(value) || cJSON_IsObject(value)) {
        return 1;
    }
    char *printed = cJSON_IsString(value) ? NULL : cJSON_PrintUnformatted(value);
    const char *text = cJSON_IsString(value) ? value->valuestring : printed;
    int is_added = text != NULL && cJSON_AddStringToObject(variables, value->string, text) != NULL;
    cJSON_free(printed);
    return is_added;
}

/** The variables settings sets, freed; NULL when memory runs out. */
static cJSON *variables_of(const cJSON *settings) {
    cJSON *variables = cJSON_CreateObject();
    const cJSON *set = member(settings, CLAUDE_ENVIRONMENT_SETTING);
    const cJSON *value;
    if (!cJSON_IsObject(set)) {
        return variables;
    }
    cJSON_ArrayForEach(value, set) {
        if (variables != NULL && value->string != NULL && !add_variable(variables, value)) {
            cJSON_Delete(variables);
            return NULL;
        }
    }
    return variables;
}

/** Adds whether settings name a key helper, null when they leave it as it is; 0 when memory runs out. */
static int add_key_helper(cJSON *layer, const cJSON *settings) {
    const char *helper = json_text(settings, CLAUDE_KEY_HELPER_SETTING);
    return (helper == NULL ? cJSON_AddNullToObject(layer, "hasKeyHelper")
                           : cJSON_AddBoolToObject(layer, "hasKeyHelper", helper[0] != '\0')) != NULL;
}

/** The setting of settings that has the user sign in to a gateway where Claude Code goes by it, in kind; NULL for none. */
static const char *gateway_setting(layer_kind kind, const cJSON *settings) {
    const char *method = json_text(settings, CLAUDE_LOGIN_METHOD_SETTING);
    int may_name = kind == USERS_FILE_LAYER || kind == MANAGED_FILE_LAYER || kind == MACHINE_POLICY_LAYER;
    if (may_name && method != NULL && strcmp(method, CLAUDE_GATEWAY_METHOD) == 0) {
        return CLAUDE_LOGIN_METHOD_SETTING;
    }
    return may_name && filled_text(json_text(settings, CLAUDE_GATEWAY_SETTING)) != NULL ? CLAUDE_GATEWAY_SETTING : NULL;
}

/** Adds the names of the settings of a model that settings has; 0 when memory runs out. */
static int add_model_settings(cJSON *layer, const cJSON *settings) {
    static const char *const MODELS[] = CLAUDE_MODEL_SETTINGS;
    cJSON *names = cJSON_AddArrayToObject(layer, "modelSettings");
    int are_added = names != NULL;
    for (size_t index = 0; index < sizeof MODELS / sizeof *MODELS; index++) {
        const cJSON *setting = member(settings, MODELS[index]);
        int is_set = setting != NULL && !cJSON_IsNull(setting);
        are_added = are_added && (!is_set || add_text_to(names, MODELS[index]));
    }
    return are_added;
}

/** Keeps a copy of all the settings of `--settings`, which are handed on in this program's own; 0 when memory runs out. */
static int keep_whole(cJSON *layer, const layer_origin *origin, const cJSON *settings) {
    cJSON *copy = origin->kind == ARGUMENT_LAYER && settings != NULL ? cJSON_Duplicate(settings, 1) : NULL;
    if (origin->kind != ARGUMENT_LAYER || settings == NULL || (copy != NULL && cJSON_AddItemToObject(layer, "settings", copy))) {
        return 1;
    }
    cJSON_Delete(copy);
    return 0;
}

static int is_switched_off(const cJSON *settings, const char *name) {
    const char *said = json_text(member(settings, CLAUDE_PERMISSIONS_SETTING), name);
    return said != NULL && strcmp(said, CLAUDE_SWITCHED_OFF) == 0;
}

/** Adds what settings have a session start with; 0 when memory runs out. */
static int add_start(cJSON *layer, const cJSON *settings) {
    return add_optional_text(layer, "startModel", json_text(settings, "model")) &&
           add_optional_text(layer, "startMode", json_text(member(settings, CLAUDE_PERMISSIONS_SETTING), CLAUDE_MODE_SETTING)) &&
           cJSON_AddBoolToObject(layer, "isAutoOff", is_switched_off(settings, CLAUDE_NO_AUTO_SETTING)) != NULL &&
           cJSON_AddBoolToObject(layer, "isBypassOff", is_switched_off(settings, CLAUDE_NO_BYPASS_SETTING)) != NULL;
}

/** Adds what settings answer for a project's servers, as it stands there; 0 when memory runs out. */
static int add_server_answers(cJSON *layer, const cJSON *settings) {
    static const char *const NAMES[] = {CLAUDE_ALL_SERVERS_SETTING, CLAUDE_APPROVED_SERVERS_SETTING,
                                        CLAUDE_REJECTED_SERVERS_SETTING};
    for (size_t index = 0; index < sizeof NAMES / sizeof *NAMES; index++) {
        const cJSON *answer = member(settings, NAMES[index]);
        cJSON *copy = answer == NULL ? NULL : cJSON_Duplicate(answer, 1);
        if (answer != NULL && (copy == NULL || !cJSON_AddItemToObject(layer, NAMES[index], copy))) {
            cJSON_Delete(copy);
            return 0;
        }
    }
    return 1;
}

/** A layer of what settings sets, freed; NULL when memory runs out. */
static cJSON *layer_of(const layer_origin *origin, const cJSON *settings) {
    cJSON *layer = cJSON_CreateObject();
    cJSON *variables = variables_of(settings);
    int is_kept = variables != NULL && cJSON_AddItemToObject(layer, "env", variables);
    if (!is_kept) {
        cJSON_Delete(variables);
    }
    if (is_kept && cJSON_AddStringToObject(layer, "name", origin->name) != NULL &&
        cJSON_AddNumberToObject(layer, "kind", origin->kind) != NULL &&
        cJSON_AddBoolToObject(layer, "isPolicy", is_policy(settings)) != NULL &&
        cJSON_AddBoolToObject(layer, "isPassedOver", is_doubtful(origin->kind)) != NULL && add_key_helper(layer, settings) &&
        cJSON_AddBoolToObject(layer, "startsClaude", starts_claude_in_hook(settings)) != NULL &&
        add_optional_text(layer, "gatewaySetting", gateway_setting(origin->kind, settings)) && add_model_settings(layer, settings) &&
        keep_whole(layer, origin, settings) && add_server_answers(layer, settings) && add_start(layer, settings)) {
        return layer;
    }
    cJSON_Delete(layer);
    return NULL;
}

/** @implNote What is broken in the part of the registry the user may write does not stop Claude Code, and a word nobody can
 * read is none it would go by. */
static int is_broken_one_passed_by(layer_kind kind) {
    return kind == USER_POLICY_LAYER || is_doubtful(kind);
}

/** Adds what settings, which is freed, sets; 0 with *refusal set, or with it NULL when memory runs out. */
static int add_layer(cJSON *layers, const layer_origin *origin, cJSON *settings, settings_file_state state, cJSON **refusal) {
    int is_broken = state == SETTINGS_FILE_INVALID || state == SETTINGS_FILE_UNREADABLE;
    cJSON *layer = state == SETTINGS_FILE_READ ? layer_of(origin, settings) : NULL;
    cJSON_Delete(settings);
    if (is_broken && is_broken_one_passed_by(origin->kind)) {
        return 1;
    }
    if (is_broken) {
        *refusal = state == SETTINGS_FILE_INVALID ? invalid_refusal(origin) : unreadable_refusal(origin);
    }
    if (layer != NULL && cJSON_AddItemToArray(layers, layer)) {
        return 1;
    }
    cJSON_Delete(layer);
    return 0;
}

static int add_file(cJSON *layers, const char *path, const layer_origin *origin, cJSON **refusal) {
    settings_file_state state;
    cJSON *settings = read_settings_file(path, &state);
    return add_layer(layers, origin, settings, state, refusal);
}

static int add_files(cJSON *layers, const cJSON *paths, layer_kind kind, cJSON **refusal) {
    int are_added = paths != NULL;
    const cJSON *path;
    cJSON_ArrayForEach(path, paths) {
        const layer_origin origin = {kind, path->valuestring};
        are_added = are_added && add_file(layers, path->valuestring, &origin, refusal);
    }
    return are_added;
}

/** Of everything else settings, which is freed, holds; NULL when memory runs out or settings is NULL. */
static cJSON *variables_alone(cJSON *settings) {
    cJSON *alone = settings == NULL ? NULL : cJSON_CreateObject();
    cJSON *variables = cJSON_DetachItemFromObjectCaseSensitive(settings, CLAUDE_ENVIRONMENT_SETTING);
    if (variables != NULL && (alone == NULL || !cJSON_AddItemToObject(alone, CLAUDE_ENVIRONMENT_SETTING, variables))) {
        cJSON_Delete(variables);
        cJSON_Delete(alone);
        alone = NULL;
    }
    cJSON_Delete(settings);
    return alone;
}

/**
 * Whether a state file without settings, which state says why, is one Claude Code finds nothing in; 0 with *refusal set, or
 * with it NULL when memory runs out.
 *
 * @implNote It sets a broken one aside, but stops at a broken one under the older name.
 */
static int may_pass_state(const layer_origin *origin, settings_file_state state, cJSON **refusal) {
    int is_out_of_memory = state == SETTINGS_FILE_OUT_OF_MEMORY;
    int is_stopping = (state == SETTINGS_FILE_INVALID && is_older_state_file(origin->name)) ||
                      (state == SETTINGS_FILE_UNREADABLE && !is_folder(origin->name, &is_out_of_memory));
    if (is_stopping && !is_out_of_memory) {
        *refusal = state == SETTINGS_FILE_INVALID ? invalid_refusal(origin) : unreadable_refusal(origin);
    }
    return !is_stopping && !is_out_of_memory;
}

/** Adds what Claude Code's state file sets, whose variables alone count, whatever keeps the settings files from counting. */
static int add_state_file(cJSON *layers, const claude_session *session, cJSON **refusal) {
    settings_file_state state = SETTINGS_FILE_READ;
    char *path = NULL;
    if (!claude_state_file(session->environment, &path)) {
        return 0;
    }
    cJSON *held = path == NULL ? NULL : read_settings_file(path, &state);
    int is_held = held != NULL;
    cJSON *variables = variables_alone(held);
    const layer_origin origin = {STATE_LAYER, path};
    int is_added = is_held ? variables != NULL && add_layer(layers, &origin, variables, state, refusal)
                           : may_pass_state(&origin, state, refusal);
    spisor_memory_release(path);
    return is_added;
}

static int add_files_of(cJSON *layers, const claude_session *session, const char *folder, int sources, layer_kind kind,
                        cJSON **refusal) {
    cJSON *paths = claude_settings_files(session->environment, folder, sources, !IS_WINDOWS);
    int are_added = add_files(layers, paths, kind, refusal);
    cJSON_Delete(paths);
    return are_added;
}

/** path, from folder on where it is relative; freed, NULL when memory runs out. */
static char *path_from(const char *folder, const char *path) {
    const char *segments[2] = {folder, path};
    return spisor_path_is_absolute(IS_WINDOWS, path) ? spisor_memory_duplicate_text(path)
                                                     : spisor_path_join(IS_WINDOWS, segments, 2);
}

static int add_users_files(cJSON *layers, const claude_session *session, const settings_arguments *read, cJSON **refusal) {
    char *root = path_from(session->folder, read->project_root == NULL ? "." : read->project_root);
    int are_added = root != NULL &&
                    add_files_of(layers, session, session->folder, read->sources & USERS_SETTINGS, USERS_FILE_LAYER, refusal) &&
                    add_files_of(layers, session, root, read->sources & PROJECTS_SETTINGS, SHARED_FILE_LAYER, refusal) &&
                    add_files_of(layers, session, root, read->sources & LOCAL_SETTINGS, LOCAL_FILE_LAYER, refusal);
    spisor_memory_release(root);
    return are_added;
}

int is_json_argument(const char *text) {
    size_t length = strlen(text);
    const char *begin = text + strspn(text, " \t\r\n");
    while (length > 0 && strchr(" \t\r\n", text[length - 1]) != NULL) {
        length--;
    }
    return *begin == '{' && text[length - 1] == '}';
}

/** @implNote Its name is never told: it can be JSON that lacks a brace, with a key in it. */
static int add_named_file(cJSON *layers, const char *folder, const char *name, layer_kind kind, cJSON **refusal) {
    const layer_origin origin = {kind, "the file named by " CLAUDE_SETTINGS_ARGUMENT};
    char *path = path_from(folder, name);
    int is_added = path != NULL && add_file(layers, path, &origin, refusal);
    spisor_memory_release(path);
    return is_added;
}

/** Adds what value gives to `--settings`, NULL and an empty one giving nothing. */
static int add_argument(cJSON *layers, const char *folder, const char *value, layer_kind kind, cJSON **refusal) {
    const layer_origin origin = {kind, "the " CLAUDE_SETTINGS_ARGUMENT " argument"};
    settings_file_state state = SETTINGS_FILE_READ;
    if (value == NULL || value[0] == '\0') {
        return 1;
    }
    if (!is_json_argument(value)) {
        return add_named_file(layers, folder, value, kind, refusal);
    }
    cJSON *settings = parse_settings_json((const uint8_t *)value, strlen(value), &state);
    return add_layer(layers, &origin, settings, state, refusal);
}

/** Adds each `--settings` that may count and may not. */
static int add_doubtful(cJSON *layers, const claude_session *session, const settings_arguments *read, cJSON **refusal) {
    int are_added = 1;
    for (size_t at = read->is_unsure ? 0 : read->end; are_added && at < session->argument_count; at++) {
        const char *value = settings_given_at(session->arguments, session->argument_count, at);
        are_added = add_argument(layers, session->folder, value, at < read->end ? UNSURE_LAYER : BEHIND_LAYER, refusal);
    }
    return are_added;
}

static int add_registry_value(cJSON *layers, const managed_registry_key *key, layer_kind kind, cJSON **refusal) {
    const layer_origin origin = {kind, key->name == NULL ? "" : key->name};
    settings_file_state state;
    cJSON *settings = read_managed_registry(key, &state);
    return add_layer(layers, &origin, settings, state, refusal);
}

static cJSON *unlisted_refusal(const char *folder) {
    return managed_source_refusal(folder, " holds a folder managed-settings.d that cannot be listed");
}

static int add_managed_files(cJSON *layers, const char *folder, cJSON **refusal) {
    settings_file_state state;
    cJSON *paths = managed_settings_files(folder, &state);
    if (state == SETTINGS_FILE_UNREADABLE) {
        *refusal = unlisted_refusal(folder);
    }
    int are_added = add_files(layers, paths, MANAGED_FILE_LAYER, refusal);
    cJSON_Delete(paths);
    return are_added;
}

static layer_kind kind_of(const cJSON *layer) {
    const cJSON *kind = member(layer, "kind");
    return cJSON_IsNumber(kind) ? (layer_kind)kind->valueint : USERS_FILE_LAYER;
}

int is_managed_layer(const cJSON *layer) {
    return kind_of(layer) >= USER_POLICY_LAYER;
}

cJSON *take_given_settings(cJSON *layers) {
    cJSON *layer;
    cJSON_ArrayForEach(layer, layers) {
        if (kind_of(layer) == ARGUMENT_LAYER) {
            return cJSON_DetachItemFromObjectCaseSensitive(layer, "settings");
        }
    }
    return NULL;
}

int is_users_layer(const cJSON *layer) {
    return kind_of(layer) == USERS_FILE_LAYER;
}

int is_shared_layer(const cJSON *layer) {
    return kind_of(layer) == SHARED_FILE_LAYER;
}

int is_local_layer(const cJSON *layer) {
    return kind_of(layer) == LOCAL_FILE_LAYER;
}

int is_repositorys_layer(const cJSON *layer) {
    return is_shared_layer(layer) || is_local_layer(layer);
}

int is_doubtful_layer(const cJSON *layer) {
    return is_doubtful(kind_of(layer));
}

int is_behind_options(const cJSON *layer) {
    return kind_of(layer) == BEHIND_LAYER;
}

int is_passed_over(const cJSON *layer) {
    return cJSON_IsTrue(member(layer, "isPassedOver"));
}

/** Whether one of layers of kind or one that ranks above it sets anything of a policy. */
static int is_policy_from(const cJSON *layers, layer_kind kind) {
    const cJSON *layer;
    cJSON_ArrayForEach(layer, layers) {
        if (kind_of(layer) >= kind && cJSON_IsTrue(member(layer, "isPolicy"))) {
            return 1;
        }
    }
    return 0;
}

int is_setting_layer(const cJSON *layers, const cJSON *layer) {
    return !is_passed_over(layer) &&
           !(kind_of(layer) == MANAGED_FILE_LAYER && is_policy_from(layers, MACHINE_POLICY_LAYER));
}

static void pass_over_users_policy(cJSON *layers) {
    int is_passed = is_policy_from(layers, MANAGED_FILE_LAYER);
    cJSON *layer;
    cJSON_ArrayForEach(layer, layers) {
        if (is_passed && kind_of(layer) == USER_POLICY_LAYER) {
            cJSON_SetBoolValue(cJSON_GetObjectItemCaseSensitive(layer, "isPassedOver"), 1);
        }
    }
}

static int add_managed(cJSON *layers, const managed_place *managed, cJSON **refusal) {
    int are_added = add_registry_value(layers, &managed->user_key, USER_POLICY_LAYER, refusal) &&
                    (managed->folder == NULL || add_managed_files(layers, managed->folder, refusal)) &&
                    add_registry_value(layers, &managed->machine_key, MACHINE_POLICY_LAYER, refusal);
    pass_over_users_policy(layers);
    return are_added;
}

cJSON *claude_settings_layers(const claude_session *session, cJSON **refusal) {
    const settings_arguments arguments = read_settings_arguments(session->arguments, session->argument_count);
    cJSON *layers = cJSON_CreateArray();
    *refusal = NULL;
    if (layers != NULL && add_state_file(layers, session, refusal) && add_users_files(layers, session, &arguments, refusal) &&
        add_argument(layers, session->folder, arguments.settings, ARGUMENT_LAYER, refusal) &&
        add_doubtful(layers, session, &arguments, refusal) &&
        add_managed(layers, &session->managed, refusal)) {
        return layers;
    }
    cJSON_Delete(layers);
    return NULL;
}

/** What layer has the variable called name as, NULL where it sets none or Claude Code does not go by it. */
static const char *variable_of(const cJSON *layer, const char *name) {
    int is_nobodys = is_repositorys_layer(layer) && strcmp(name, CLAUDE_LOGIN_TOKEN_VARIABLE) == 0;
    return is_nobodys || is_passed_over(layer) ? NULL : spisor_program_variable(member(layer, "env"), name);
}

/** Sets over environment what layer holds of a login and of bare mode, an emptied one too; 0 when memory runs out. */
static int set_logins(cJSON *environment, const cJSON *layer) {
    static const char *const LOGINS[] = {CLAUDE_KEY_VARIABLE, CLAUDE_LOGIN_TOKEN_VARIABLE, CLAUDE_TOKEN_VARIABLE,
                                         CLAUDE_BARE_VARIABLE};
    for (size_t index = 0; index < sizeof LOGINS / sizeof *LOGINS; index++) {
        const char *value = variable_of(layer, LOGINS[index]);
        if (value != NULL && !spisor_program_set_variable(environment, LOGINS[index], value)) {
            return 0;
        }
    }
    return 1;
}

cJSON *environment_with_logins_of(const cJSON *environment, const cJSON *layers) {
    cJSON *whole = cJSON_Duplicate(environment, 1);
    const cJSON *layer;
    cJSON_ArrayForEach(layer, layers) {
        if (whole != NULL && !set_logins(whole, layer)) {
            cJSON_Delete(whole);
            return NULL;
        }
    }
    return whole;
}

/** Whether value, trimmed and in any case, is word. */
static int is_word(const char *value, const char *word) {
    value += strspn(value, " \t");
    while (*word != '\0' && tolower((unsigned char)*value) == *word) {
        value++;
        word++;
    }
    return *word == '\0' && is_blank(value);
}

const char *variable_in_force(const cJSON *environment, const cJSON *layers, const char *name, const cJSON **setter) {
    const char *held = spisor_program_variable(environment, name);
    const cJSON *layer;
    *setter = NULL;
    cJSON_ArrayForEach(layer, layers) {
        const char *value = variable_of(layer, name);
        if (value != NULL) {
            held = value;
            *setter = layer;
        }
    }
    return filled_text(held);
}

int is_address_settled(const cJSON *layers) {
    const cJSON *setter;
    return variable_in_force(NULL, layers, CLAUDE_ADDRESS_VARIABLE, &setter) != NULL && !is_repositorys_layer(setter);
}

int add_setter(cJSON *said, const char *variable, const cJSON *setter) {
    int is_managed = setter != NULL && is_managed_layer(setter);
    return add_optional_text(said, "variable", variable) &&
           add_optional_text(said, "file", setter == NULL ? NULL : json_text(setter, "name")) &&
           cJSON_AddBoolToObject(said, "isManaged", is_managed) != NULL;
}

int is_switched_on(const char *value) {
    return value != NULL && (is_word(value, "1") || is_word(value, "true") || is_word(value, "yes") || is_word(value, "on"));
}

int is_bare_mode(const claude_session *session, const cJSON *settled) {
    return read_settings_arguments(session->arguments, session->argument_count).is_bare ||
           is_switched_on(spisor_program_variable(settled, CLAUDE_BARE_VARIABLE));
}

const cJSON *key_helper_layer(const cJSON *layers, int is_bare) {
    const cJSON *naming = NULL;
    const cJSON *layer;
    cJSON_ArrayForEach(layer, layers) {
        const cJSON *named = member(layer, "hasKeyHelper");
        int is_read = is_setting_layer(layers, layer) && (!is_bare || kind_of(layer) == ARGUMENT_LAYER);
        if (is_read && cJSON_IsBool(named)) {
            naming = cJSON_IsTrue(named) ? layer : NULL;
        }
    }
    return naming;
}

int has_key_helper(const cJSON *layers, int is_bare) {
    return key_helper_layer(layers, is_bare) != NULL;
}

const cJSON *login_layer(const cJSON *layers) {
    const cJSON *layer;
    cJSON_ArrayForEach(layer, layers) {
        const cJSON *set = member(layer, "env");
        if (cJSON_IsTrue(member(layer, "hasKeyHelper")) || filled_text(spisor_program_variable(set, CLAUDE_KEY_VARIABLE)) != NULL ||
            filled_text(spisor_program_variable(set, CLAUDE_TOKEN_VARIABLE)) != NULL) {
            return layer;
        }
    }
    return NULL;
}

const cJSON *token_emptying_layer(const cJSON *layers) {
    const cJSON *emptying = NULL;
    const cJSON *layer;
    cJSON_ArrayForEach(layer, layers) {
        const char *token = spisor_program_variable(member(layer, "env"), CLAUDE_TOKEN_VARIABLE);
        if (!is_passed_over(layer) && token != NULL) {
            emptying = is_blank(token) ? layer : NULL;
        }
    }
    return emptying;
}
