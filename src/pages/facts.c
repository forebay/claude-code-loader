#include "pages/facts.h"

#include <string.h>

#include "application.h"
#include "auto_mode.h"
#include "checkout.h"
#include "claude.h"
#include "cli/refusal.h"
#include "environment/settings_layers.h"
#include "environment/uncounted_settings.h"
#include "front_door.h"
#include "loader_id.h"
#include "own_login.h"
#include "program/environment.h"
#include "program/service_refusal.h"
#include "said.h"
#include "servers.h"
#include "sessions_seen.h"
#include "settled_login.h"
#include "spisor/allocation.h"
#include "spisor/path.h"
#include "start_overruled.h"
#include "start_settings.h"
#include "system.h"
#include "text.h"

/** The front door's token never stands in the environment of the user, so no text is taken for it. */
#define NO_PLACEHOLDER ""
/** The id of the problem `ui` tells of the catalog. */
#define CATALOG_PROBLEM "catalog"

/* The folder. */

/** Whether path begins with folder; Windows writes one path with either slash. */
static int begins_with(const char *path, const char *folder, size_t length) {
    for (size_t index = 0; index < length; index++) {
        int is_slash = IS_WINDOWS && strchr("/\\", folder[index]) != NULL && path[index] != '\0' && strchr("/\\", path[index]) != NULL;
        if (path[index] != folder[index] && !is_slash) {
            return 0;
        }
    }
    return 1;
}

char *shortened_path(const cJSON *environment, const char *path) {
    const char *home = spisor_program_user_home(environment);
    size_t length = home == NULL ? 0 : strlen(home);
    int is_below = length > 0 && begins_with(path, home, length) && strchr("/\\", path[length]) != NULL;
    const char *parts[2] = {is_below ? "~" : "", is_below ? path + length : path};
    return spisor_joined_text(parts, 2);
}

char *claude_places_said(const cJSON *environment) {
    char *binary = vendors_binary(environment);
    if (binary == NULL && spisor_program_user_home(environment) == NULL) {
        return spisor_memory_duplicate_text("on your PATH");
    }
    char *place = binary == NULL ? NULL : shortened_path(environment, binary);
    const char *parts[2] = {"on your PATH or at ", place};
    char *said = place == NULL ? NULL : spisor_joined_text(parts, 2);
    spisor_memory_release(place);
    spisor_memory_release(binary);
    return said;
}

static char *folder_said(const cJSON *environment, const char *folder) {
    int is_out_of_memory = 0;
    char *root = checkout_root(folder, &is_out_of_memory);
    char *branch = root == NULL ? NULL : checkout_branch(root, &is_out_of_memory);
    char *shortened = shortened_path(environment, folder);
    const char *parts[3] = {shortened, root == NULL ? ", no git here" : branch == NULL ? ", on no branch" : " on ",
                            branch == NULL ? "" : branch};
    char *said = shortened == NULL || is_out_of_memory ? NULL : spisor_joined_text(parts, 3);
    spisor_memory_release(shortened);
    spisor_memory_release(branch);
    spisor_memory_release(root);
    return said;
}

static int read_folder(page_facts *facts, const claude_session *session) {
    facts->folder = session->folder == NULL ? spisor_memory_duplicate_text("a folder that is gone")
                                            : folder_said(session->environment, session->folder);
    return facts->folder != NULL;
}

/* The start and the login. */

/** Whether refusal, set by what just failed, says why; it did not when memory ran out. */
static int is_told(const cJSON *refusal) {
    return refusal != NULL;
}

static int read_login(page_facts *facts, const claude_session *session, const cJSON *layers) {
    int is_out_of_memory = 0;
    facts->has_own_login = layers == NULL
                               ? has_own_login(session->environment, NO_PLACEHOLDER, session->is_on_mac, &is_out_of_memory)
                               : is_own_login_settled(session, layers, NO_PLACEHOLDER, &is_out_of_memory);
    facts->login_methods = is_out_of_memory ? NULL : login_methods_set(session, layers, facts->has_own_login);
    return facts->login_methods != NULL;
}

static cJSON *missing_refusal(const cJSON *environment) {
    char *places = claude_places_said(environment);
    const char *parts[2] = {CLAUDE_LABEL " was not found ", places};
    cJSON *refusal = places == NULL ? NULL : cli_refusal(parts, 2, "install " CLAUDE_LABEL ", or put it on your PATH");
    spisor_memory_release(places);
    return refusal;
}

/** Looks for Claude Code; without one that is the refusal of a start. */
static int read_binary(page_facts *facts, const claude_pages_place *place) {
    if (!place->find(place->context, &facts->binary, &facts->search_refusal)) {
        facts->start_refusal = cJSON_Duplicate(facts->search_refusal, 1);
        return is_told(facts->start_refusal);
    }
    if (facts->binary == NULL) {
        facts->start_refusal = missing_refusal(place->session->environment);
    }
    return facts->binary != NULL || is_told(facts->start_refusal);
}

/** Reads what of the settings speaks against a start; *refusal is that, NULL for nothing. */
static int read_refusal(page_facts *facts, const claude_session *session, cJSON **layers, cJSON **refusal) {
    *layers = claude_settings_layers(session, refusal);
    if (*layers == NULL) {
        facts->unread_refusal = cJSON_Duplicate(*refusal, 1);
        return is_told(facts->unread_refusal);
    }
    facts->uncounted = uncounted_settings(session, *layers, refusal);
    return facts->uncounted != NULL || is_told(*refusal);
}

/**
 * Reads what of the settings will not count once a start has a front door, which it has not yet.
 *
 * @implNote A door nobody asks stands for it, since what counts depends on there being one and not on where it is.
 */
static int read_uncounted(page_facts *facts, const claude_session *session, const cJSON *layers) {
    claude_session started = *session;
    cJSON *refusal = NULL;
    started.door = (front_door){"http://127.0.0.1", CLAUDE_TOKEN_PREFIX "nobody"};
    cJSON *uncounted = uncounted_settings(&started, layers, &refusal);
    int is_read = uncounted != NULL || is_told(refusal);
    cJSON_Delete(refusal);
    if (uncounted != NULL) {
        cJSON_Delete(facts->uncounted);
        facts->uncounted = uncounted;
    }
    return is_read;
}

/** Reads what holds in place of the user's settings; layers is NULL where they cannot be read. */
static int read_overruled(page_facts *facts, const claude_session *session, const cJSON *layers) {
    if (layers == NULL || facts->uncounted == NULL) {
        return 1;
    }
    facts->overruled = start_overruled(session->environment, layers, facts->has_own_login);
    return facts->overruled != NULL && read_uncounted(facts, session, layers);
}

/** What speaks against a start: the folder before the settings, and those before a Claude Code that is not there. */
static int read_start_refusal(page_facts *facts, const claude_pages_place *place, cJSON **layers) {
    cJSON *refusal = NULL;
    if (place->start_refusal != NULL) {
        refusal = cJSON_Duplicate(place->start_refusal, 1);
    } else if (!read_refusal(facts, place->session, layers, &refusal)) {
        cJSON_Delete(refusal);
        return 0;
    }
    if (refusal != NULL) {
        cJSON_Delete(facts->start_refusal);
        facts->start_refusal = refusal;
    }
    return refusal != NULL || place->start_refusal == NULL;
}

static int read_start(page_facts *facts, const claude_pages_place *place) {
    cJSON *layers = NULL;
    int is_read = read_start_refusal(facts, place, &layers) && read_login(facts, place->session, layers) &&
                  read_overruled(facts, place->session, layers);
    facts->check_named = is_read ? auto_mode_named(place->session->environment, layers) : NULL;
    is_read = facts->check_named != NULL;
    cJSON_Delete(layers);
    facts->start = is_read ? start_settings(place->session->environment, &facts->settings_refusal) : NULL;
    return is_read && (facts->start != NULL || is_told(facts->settings_refusal));
}

int is_login_unknown(const page_facts *facts) {
    return !facts->has_own_login && facts->unread_refusal != NULL;
}

const cJSON *unread_settings(const page_facts *facts) {
    return facts->settings_refusal != NULL ? facts->settings_refusal : facts->unread_refusal;
}

int is_same_folder(const char *one, const char *other) {
#if defined(_WIN32)
    return _stricmp(one, other) == 0;
#else
    return strcmp(one, other) == 0;
#endif
}

static const cJSON *last_in(const cJSON *seen, const char *place) {
    const cJSON *session;
    cJSON_ArrayForEach(session, seen) {
        const char *folder = json_text(session, "folder");
        if (folder != NULL && is_same_folder(folder, place)) {
            return session;
        }
    }
    return NULL;
}

static int read_sessions(page_facts *facts, const claude_pages_place *place) {
    facts->seen = sessions_seen(place->record, &facts->seen_refusal);
    facts->last_session = place->session->folder == NULL ? NULL : last_in(facts->seen, place->session->folder);
    return facts->seen != NULL || is_told(facts->seen_refusal);
}

/** @implNote Without a Claude Code none is signed in to, so a name stands for it that every server may be handed to. */
static int read_servers(page_facts *facts, const claude_pages_place *place) {
    const claude_session *session = place->session;
    if (session->folder == NULL) {
        facts->servers_refusal = cJSON_Duplicate(place->start_refusal, 1);
        return is_told(facts->servers_refusal);
    }
    facts->servers = claude_servers(session, facts->binary == NULL ? "claude" : facts->binary, &facts->server_entries,
                                    &facts->servers_refusal);
    return facts->servers != NULL || is_told(facts->servers_refusal);
}

/* The plugins. */

static const runtime_config_plugin *front_door_of(const runtime_ui_session_answer *session) {
    for (size_t index = 0; index < session->plugin_count; index++) {
        if (strcmp(session->plugins[index].id, FRONT_DOOR_PLUGIN) == 0) {
            return session->plugins[index].config;
        }
    }
    return NULL;
}

/** How many plugins cannot be used, by problems; the one about the catalog is no plugin's. */
static size_t broken_plugins(const spisor_value *problems) {
    size_t count = 0;
    if (problems == NULL || problems->kind != SPISOR_VALUE_LIST) {
        return 0;
    }
    for (size_t index = 0; index < problems->count; index++) {
        const spisor_value *id = spisor_value_member(&problems->items[index], "id", strlen("id"));
        count += id != NULL && id->kind == SPISOR_VALUE_TEXT && strcmp(id->text, CATALOG_PROBLEM) != 0;
    }
    return count;
}

static spisor_status read_session_at(page_facts *facts, const claude_pages_place *place, const runtime_places_answer *places,
                                     const runtime_variable *variables, size_t count, spisor_refusal *why) {
    runtime_ui_session_argument argument = SPISOR_INIT(runtime_ui_session_argument);
    argument.places = places;
    argument.loader = place->session->loader_id;
    argument.environment = variables;
    argument.environment_count = count;
    return place->ui->session(place->ui->context, &argument, &facts->session, why);
}

/** The file the front door keeps the limits in, freed; NULL with *status saying why. */
static char *limits_record(const claude_pages_place *place, const runtime_places_answer *places, spisor_status *status) {
    runtime_plugin_places at = {(uint32_t)sizeof at, places->portable, places->cache};
    runtime_paths_resolve_argument argument = SPISOR_INIT(runtime_paths_resolve_argument);
    runtime_paths_answer folders = SPISOR_INIT(runtime_paths_answer);
    argument.home = places->home;
    argument.plugin = FRONT_DOOR_PLUGIN;
    argument.places = &at;
    *status = place->paths->resolve(place->paths->context, &argument, &folders, NULL);
    const char *segments[] = {folders.portable, FRONT_DOOR_LIMITS_FILE};
    char *record = *status == SPISOR_OK ? spisor_path_join(IS_WINDOWS, segments, 2) : NULL;
    *status = *status == SPISOR_OK && record == NULL ? SPISOR_OUT_OF_MEMORY : *status;
    place->paths->release_answer(place->paths->context, &folders);
    return record;
}

/** @implNote Limits that were not read count as unreadable, which is what the facts begin with. */
static spisor_status read_limits(page_facts *facts, const claude_pages_place *place, const runtime_places_answer *places) {
    spisor_status status;
    char *record = limits_record(place, places, &status);
    if (record != NULL && !usage_limits_read(place->flow, record, &facts->limits)) {
        status = SPISOR_OUT_OF_MEMORY;
    }
    spisor_memory_release(record);
    return status == SPISOR_OUT_OF_MEMORY ? status : SPISOR_OK;
}

static int read_plugins(page_facts *facts, const claude_pages_place *place) {
    runtime_places_resolve_argument argument = SPISOR_INIT(runtime_places_resolve_argument);
    runtime_places_answer places = SPISOR_INIT(runtime_places_answer);
    spisor_refusal why = SPISOR_INIT(spisor_refusal);
    runtime_variable *variables = spisor_program_variables(place->session->environment, &argument.environment_count);
    argument.environment = variables;
    spisor_status status = variables == NULL ? SPISOR_OUT_OF_MEMORY
                                             : place->places->resolve(place->places->context, &argument, &places, &why);
    if (status == SPISOR_OK) {
        status = read_limits(facts, place, &places);
    }
    if (status == SPISOR_OK) {
        status = read_session_at(facts, place, &places, variables, argument.environment_count, &why);
    }
    facts->plugins_refusal = status == SPISOR_OK ? NULL : spisor_program_service_refusal(LOADER_COMMAND, status, &why);
    place->places->release_answer(place->places->context, &places);
    place->places->release_refusal(place->places->context, &why);
    spisor_memory_release(variables);
    facts->broken_plugin_count = status == SPISOR_OK ? broken_plugins(facts->session.problems) : 0;
    facts->front_door = status == SPISOR_OK ? front_door_of(&facts->session) : NULL;
    return status == SPISOR_OK || is_told(facts->plugins_refusal);
}

/* The models. */

static cJSON *said_model(const forebay_pages_model *offered) {
    cJSON *model = cJSON_CreateObject();
    return whole_or_nothing(model, model != NULL && cJSON_AddStringToObject(model, "id", offered->model) != NULL &&
                                       cJSON_AddStringToObject(model, "name", offered->name) != NULL);
}

static cJSON *said_provider(const forebay_pages_provider *offering) {
    cJSON *provider = cJSON_CreateObject();
    cJSON *models = cJSON_CreateArray();
    int is_whole = provider != NULL && models != NULL && cJSON_AddStringToObject(provider, "name", offering->name) != NULL;
    for (size_t index = 0; is_whole && index < offering->model_count; index++) {
        is_whole = add_list_item(models, said_model(&offering->models[index]));
    }
    if (!is_whole) {
        cJSON_Delete(models);
        cJSON_Delete(provider);
        return NULL;
    }
    return add_new_item(provider, "models", models) ? provider : whole_or_nothing(provider, 0);
}

static int take_offers(page_facts *facts, const forebay_pages_offers_answer *offers) {
    int is_whole = 1;
    facts->are_providers_read = offers->is_read != 0;
    facts->provider_count = (int)offers->provider_count;
    for (size_t index = 0; is_whole && index < offers->provider_count; index++) {
        const forebay_pages_provider *provider = &offers->providers[index];
        is_whole = provider->has_said ? add_list_item(facts->offered, said_provider(provider))
                                      : add_text_to(facts->asked_providers, provider->name);
    }
    return is_whole;
}

static int read_offers(page_facts *facts, const claude_pages_place *place, forebay_pages_handle *providers) {
    const forebay_pages_definition *pages = place->provider_pages;
    forebay_pages_offers_answer offers = SPISOR_INIT(forebay_pages_offers_answer);
    spisor_refusal why = SPISOR_INIT(spisor_refusal);
    facts->offered = cJSON_CreateArray();
    facts->asked_providers = cJSON_CreateArray();
    int is_read = facts->offered != NULL && facts->asked_providers != NULL &&
                  pages->offers(pages->context, providers, &offers, &why) == SPISOR_OK && take_offers(facts, &offers);
    pages->release_offers_answer(pages->context, &offers);
    pages->release_refusal(pages->context, &why);
    return is_read;
}

static int is_offering(const cJSON *offered, const char *name) {
    const cJSON *provider;
    cJSON_ArrayForEach(provider, offered) {
        if (strcmp(json_text(provider, "name"), name) == 0) {
            return 1;
        }
    }
    return 0;
}

static cJSON *silent_provider(const char *name) {
    cJSON *provider = cJSON_CreateObject();
    return whole_or_nothing(provider, provider != NULL && cJSON_AddStringToObject(provider, "name", name) != NULL &&
                                          cJSON_AddNullToObject(provider, "models") != NULL);
}

/** Adds to offered each provider of a chosen model that is not among them as one that has not said what it offers. */
static int add_silent_providers(cJSON *offered, const cJSON *choices) {
    int is_whole = 1;
    const cJSON *slot;
    const cJSON *entry;
    cJSON_ArrayForEach(slot, member(choices, "slots")) {
        cJSON_ArrayForEach(entry, member(slot, "chain")) {
            const char *name = json_text(entry, "provider");
            if (is_whole && name != NULL && !is_offering(offered, name)) {
                is_whole = add_list_item(offered, silent_provider(name));
            }
        }
    }
    return is_whole;
}

login_method page_login(const page_facts *facts) {
    return login_method_of(facts->login_methods, facts->login_answer);
}

/** @implNote A start goes by the files alone, so where they know of no login it hands the front door's token, whatever is said. */
int is_login_answering(const page_facts *facts) {
    login_kind kind = page_login(facts).kind;
    return facts->has_own_login && kind != LOGIN_NONE && kind != LOGIN_OTHER_SERVICE;
}

int is_claude_login_paying(const page_facts *facts) {
    return is_login_answering(facts) && page_login(facts).kind == LOGIN_CLAUDE;
}

model_place page_model_place(const page_facts *facts, const claude_pages_place *place) {
    return (model_place){place->flow, place->config, facts->front_door, facts->offered, is_login_answering(facts)};
}

static int look_at_choices(page_facts *facts, const claude_pages_place *place) {
    model_place from = page_model_place(facts, place);
    cJSON_Delete(facts->choices);
    cJSON_Delete(facts->choices_refusal);
    facts->choices_refusal = NULL;
    facts->choices = model_choices(&from, &facts->choices_refusal);
    return facts->choices != NULL || is_told(facts->choices_refusal);
}

static cJSON *no_front_door(void) {
    static const char *const MISSING = "the plugin " FRONT_DOOR_PLUGIN ", whose settings hold what you chose, is off or damaged";
    return cli_refusal(&MISSING, 1, "switch it on or repair it on the page of the spisor plugins");
}

/** @implNote A connector that is silent is known by its id alone, so any model nobody offers may still be one of its. */
static int read_choices(page_facts *facts, const claude_pages_place *place) {
    if (facts->front_door == NULL) {
        facts->choices_refusal = facts->plugins_refusal == NULL ? no_front_door() : cJSON_Duplicate(facts->plugins_refusal, 1);
        return is_told(facts->choices_refusal);
    }
    int have_all_said = facts->are_providers_read && cJSON_GetArraySize(facts->asked_providers) == 0;
    if (!look_at_choices(facts, place)) {
        return 0;
    }
    return have_all_said || facts->choices == NULL ||
           (add_silent_providers(facts->offered, facts->choices) && look_at_choices(facts, place));
}

int page_facts_take_login(page_facts *facts, const claude_pages_place *place, const cJSON *answer) {
    int was_answering = is_login_answering(facts);
    if (answer == NULL ? facts->login_answer == NULL : cJSON_Compare(facts->login_answer, answer, 1)) {
        return 1;
    }
    cJSON_Delete(facts->login_answer);
    facts->login_answer = answer == NULL ? NULL : cJSON_Duplicate(answer, 1);
    if (answer != NULL && facts->login_answer == NULL) {
        return 0;
    }
    return was_answering == is_login_answering(facts) || facts->front_door == NULL || look_at_choices(facts, place);
}

int page_facts_read(page_facts *facts, const claude_pages_place *place, forebay_pages_handle *providers) {
    page_facts_end(facts, place);
    return read_folder(facts, place->session) && read_binary(facts, place) && read_start(facts, place) &&
           read_sessions(facts, place) && read_servers(facts, place) &&
           read_plugins(facts, place) && read_offers(facts, place, providers) && read_choices(facts, place);
}

void page_facts_end(page_facts *facts, const claude_pages_place *place) {
    if (facts->session.size != 0) {
        place->ui->release_session_answer(place->ui->context, &facts->session);
    }
    spisor_memory_release(facts->binary);
    spisor_memory_release(facts->folder);
    usage_limits_end(&facts->limits);
    cJSON_Delete(facts->search_refusal);
    cJSON_Delete(facts->start_refusal);
    cJSON_Delete(facts->login_methods);
    cJSON_Delete(facts->login_answer);
    cJSON_Delete(facts->start);
    cJSON_Delete(facts->settings_refusal);
    cJSON_Delete(facts->unread_refusal);
    cJSON_Delete(facts->check_named);
    cJSON_Delete(facts->overruled);
    cJSON_Delete(facts->uncounted);
    cJSON_Delete(facts->servers);
    cJSON_Delete(facts->server_entries);
    cJSON_Delete(facts->servers_refusal);
    cJSON_Delete(facts->seen);
    cJSON_Delete(facts->seen_refusal);
    cJSON_Delete(facts->plugins_refusal);
    cJSON_Delete(facts->asked_providers);
    cJSON_Delete(facts->offered);
    cJSON_Delete(facts->choices);
    cJSON_Delete(facts->choices_refusal);
    memset(facts, 0, sizeof *facts);
    facts->session.size = (uint32_t)sizeof facts->session;
}
