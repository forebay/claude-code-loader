#include <stdio.h>
#include <string.h>

#include "check.h"
#include "claude.h"
#include "environment/environment.h"
#include "environment/sizes.h"
#include "front_door.h"
#include "http_fixture.h"
#include "program/environment.h"
#include "spisor/allocation.h"
#include "spisor/file.h"
#include "spisor/json_file.h"
#include "system.h"
#include "text.h"

/**
 * @file
 * Claude Code starts with the environment it had before this program built it: test/recorded/environments.json holds
 * launches of the loader before it, each with what it was given, what its front door answered and what Claude Code was
 * started with. The front door's address, which is another at each run, stands as `<address>` there. Of a launch inside a
 * launch it holds the user's variables without what the outer one had set, which are taken out before.
 *
 * The file is a record of what was, so it is never edited: where this program departs on purpose, DEPARTURES says so. It came
 * in with the commit f815f36, "33 launches recorded from the loader as it is installed", and its cases are named as those of
 * test/end-to-end.test.ts, a number behind the later launches of one. What recorded it is not in this repository, and neither
 * the version of that loader nor the system it ran on is known.
 */

#define SECRET "/an-entry-nobody-is-told"
#define ADDRESS_LENGTH 128
#define ROUTE_COUNT (CLAUDE_TIER_COUNT + 1)
#define LAUNCHED "claude-code-loader"

/** A front door that answers as the one of a recorded launch did. */
typedef struct recorded_door {
    http_fixture *fixture;
    char address[ADDRESS_LENGTH];
    char asked_address[2 * ADDRESS_LENGTH];
    char paths[ROUTE_COUNT][ADDRESS_LENGTH];
    char *bodies[ROUTE_COUNT];
    http_route routes[ROUTE_COUNT];
} recorded_door;

static http_route answer(const char *path, const char *body) {
    return (http_route){path, body == NULL ? 404 : 200, "", body == NULL ? "{}" : body, body == NULL ? 2 : strlen(body),
                        HTTP_ROUTE_BODY_LENGTH, NULL, NULL, 0, 0};
}

static char *listing_body(const cJSON *listing) {
    cJSON *body = cJSON_CreateObject();
    char *text = NULL;
    if (cJSON_IsArray(listing)) {
        cJSON_AddItemToObject(body, "data", cJSON_Duplicate(listing, 1));
        text = cJSON_PrintUnformatted(body);
    }
    cJSON_Delete(body);
    return text;
}

static char *model_body(const char *id) {
    cJSON *body = cJSON_CreateObject();
    cJSON_AddStringToObject(body, "id", id == NULL ? "" : id);
    char *text = id == NULL ? NULL : cJSON_PrintUnformatted(body);
    cJSON_Delete(body);
    return text;
}

static void open_door(const cJSON *recorded, recorded_door *door) {
    snprintf(door->paths[0], ADDRESS_LENGTH, "%s", SECRET CLAUDE_MODELS_PATH);
    door->bodies[0] = listing_body(member(recorded, "listing"));
    for (size_t index = 0; index < CLAUDE_TIER_COUNT; index++) {
        const char *tier = CLAUDE_TIERS[index].name;
        snprintf(door->paths[index + 1], ADDRESS_LENGTH, "%s/%s", SECRET CLAUDE_MODELS_PATH, tier);
        door->bodies[index + 1] = model_body(json_text(member(recorded, "tiers"), tier));
    }
    for (size_t index = 0; index < ROUTE_COUNT; index++) {
        door->routes[index] = answer(door->paths[index], door->bodies[index]);
    }
    door->fixture = http_fixture_start(door->routes, ROUTE_COUNT);
    snprintf(door->address, ADDRESS_LENGTH, "http://127.0.0.1:%u", (unsigned)http_fixture_port(door->fixture));
    snprintf(door->asked_address, sizeof door->asked_address, "%s%s", door->address, SECRET);
}

/** What the front door was asked, freed. */
static char *close_door(recorded_door *door) {
    char *asked = http_fixture_stop(door->fixture);
    for (size_t index = 0; index < ROUTE_COUNT; index++) {
        cJSON_free(door->bodies[index]);
    }
    return asked;
}

/** The folder Claude Code keeps its state in at this launch, with the recorded files and no other. */
static void write_home(const char *home, const cJSON *files) {
    static const char *const NAMES[] = {CLAUDE_STATE_FILE, CLAUDE_TOKEN_FILE};
    CHECK(spisor_make_directories(home) == SPISOR_OK);
    for (size_t index = 0; index < sizeof NAMES / sizeof *NAMES; index++) {
        char path[512];
        const cJSON *content = member(files, NAMES[index]);
        char *text = content == NULL ? NULL : cJSON_PrintUnformatted(content);
        snprintf(path, sizeof path, "%s/%s", home, NAMES[index]);
        (void)remove(path);
        CHECK(text == NULL || spisor_replace_file(path, (const uint8_t *)text, strlen(text)) == SPISOR_OK);
        cJSON_free(text);
    }
}

static void expect_json(const cJSON *actual, const cJSON *expected, const char *part, const char *label) {
    if (!cJSON_Compare(actual, expected, 1)) {
        char *printed = cJSON_PrintUnformatted(actual);
        char *wanted = cJSON_PrintUnformatted(expected);
        fprintf(stderr, "%s: %s\n  expected %s\n  got      %s\n", label, part, wanted, printed == NULL ? "nothing" : printed);
        cJSON_free(wanted);
        cJSON_free(printed);
        check_failures++;
    }
}

static claude_session session_of(const cJSON *recorded, const recorded_door *door, const cJSON *environment) {
    int has_provider = cJSON_IsTrue(member(recorded, "hasProvider"));
    const cJSON *map = member(recorded, "modelMap");
    return (claude_session){.environment = environment,
                            .folder = SCRATCH_PATH "/environment-project",
                            .upstream = "https://api.example",
                            .loader_id = LAUNCHED,
                            .door = {door->asked_address, json_text(recorded, "authorization")},
                            .address = door->address,
                            .map = cJSON_IsNull(map) ? NULL : map,
                            .settings = member(recorded, "settings"),
                            .providers = {.is_any_enabled = has_provider, .is_any_ready = has_provider},
                            .cache = SCRATCH_PATH "/environment-cache"};
}

/** Expects of the launch recorded what it was started with, but for `changes`, {variable: its value, null for none}. */
static void expect_as_recorded(const cJSON *recorded, int is_on_mac, const cJSON *changes, const char *label) {
    const char *home = SCRATCH_PATH "/environment-home";
    recorded_door door;
    cJSON *refusal = NULL;
    claude_models models;
    cJSON *users = cJSON_Duplicate(member(recorded, "environment"), 1);
    cJSON *expected = cJSON_Duplicate(member(member(recorded, "expected"), "environment"), 1);
    const cJSON *change;
    open_door(recorded, &door);
    write_home(home, member(recorded, "files"));
    CHECK(spisor_program_set_variable(users, CLAUDE_HOME_VARIABLE, home) && spisor_program_set_variable(expected, CLAUDE_HOME_VARIABLE, home));
    CHECK(spisor_program_set_variable(expected, CLAUDE_ADDRESS_VARIABLE, door.asked_address));
    CHECK(spisor_program_set_variable(expected, "NO_PROXY", FRONT_DOOR_HOST) &&
          spisor_program_set_variable(expected, "no_proxy", FRONT_DOOR_HOST) &&
          spisor_program_set_variable(expected, CLAUDE_HEADERS_VARIABLE, FRONT_DOOR_UPSTREAM_HEADER ": https://api.example"));
    cJSON_ArrayForEach(change, changes) {
        cJSON_DeleteItemFromObjectCaseSensitive(expected, change->string);
        CHECK(cJSON_IsNull(change) || spisor_program_set_variable(expected, change->string, change->valuestring));
    }
    if (is_handed_placeholder(expected, &(front_door){door.asked_address, json_text(recorded, "authorization")})) {
        CHECK(spisor_program_set_variable(expected, CLAUDE_HOST_VARIABLE, "1"));
    }
    claude_session session = session_of(recorded, &door, users);
    session.is_on_mac = is_on_mac;
    keep_sizes(session.cache, LAUNCHED, member(recorded, "knownSizes"));
    cJSON *environment = claude_environment(&session, &models, &refusal);
    CHECK(refusal == NULL);
    expect_json(environment, expected, "the environment", label);
    expect_json(models.lines, member(member(recorded, "expected"), "lines"), "what the user is told", label);
    cJSON *sizes = known_sizes(session.cache, LAUNCHED);
    expect_json(sizes, member(member(recorded, "expected"), "sizes"), "the sizes kept", label);
    cJSON_Delete(sizes);
    cJSON_Delete(refusal);
    claude_models_end(&models);
    cJSON_Delete(environment);
    spisor_memory_release(close_door(&door));
    cJSON_Delete(expected);
    cJSON_Delete(users);
}

static const cJSON *launch_with(const cJSON *launches, const char *file) {
    const cJSON *launch;
    cJSON_ArrayForEach(launch, launches) {
        if (member(member(launch, "files"), file) != NULL) {
            return launch;
        }
    }
    return NULL;
}

/**
 * The launches this program starts otherwise than the loader before it, each with `changes` of expect_as_recorded.
 *
 * @implNote That loader took an account alone for a login. Claude Code 2.1.358 says "Not logged in" with it, but on a Mac.
 */
static const struct {
    const char *launch;
    const char *changes;
} DEPARTURES[] = {{"hands claude no placeholder when claude has a login of its own, keeping the proxy's base URL (2)",
                   "{\"ANTHROPIC_AUTH_TOKEN\": \"sk-ant-loader-proxy\"}"}};

#define DEPARTURE_COUNT (sizeof DEPARTURES / sizeof *DEPARTURES)

/** The changes to the launch called name, freed by the caller, NULL for none; counts it in *departed. */
static cJSON *departure_of(const char *name, size_t *departed) {
    for (size_t index = 0; index < DEPARTURE_COUNT; index++) {
        if (strcmp(DEPARTURES[index].launch, name) == 0) {
            (*departed)++;
            return cJSON_Parse(DEPARTURES[index].changes);
        }
    }
    return NULL;
}

static void every_recorded_launch_starts_claude_code_as_it_did_but_for_the_departures(const cJSON *launches) {
    const cJSON *launch;
    size_t departed = 0;
    CHECK(cJSON_GetArraySize(launches) > 0);
    cJSON_ArrayForEach(launch, launches) {
        const char *name = json_text(launch, "case");
        cJSON *changes = departure_of(name, &departed);
        expect_as_recorded(launch, 0, changes, name);
        cJSON_Delete(changes);
    }
    CHECK(departed == DEPARTURE_COUNT);
}

static void on_a_mac_an_account_alone_is_a_login_as_it_was(const cJSON *launches) {
    expect_as_recorded(launch_with(launches, CLAUDE_STATE_FILE), 1, NULL, "an account alone, on a Mac");
}

/**
 * A Mac's keychain is asked before the file that says the account was signed out, so the account stays a login.
 *
 * @implNote No launch was recorded on a Mac: this is the one recorded with that file, without the front door's token.
 */
static void on_a_mac_an_account_stays_a_login_whatever_the_file_says(const cJSON *launches) {
    const cJSON *signed_out = launch_with(launches, CLAUDE_TOKEN_FILE);
    cJSON *changes = cJSON_CreateObject();
    cJSON_AddNullToObject(changes, CLAUDE_TOKEN_VARIABLE);
    CHECK(signed_out != NULL);
    expect_as_recorded(signed_out, 1, changes, "signed out, on a Mac");
    cJSON_Delete(changes);
}

/** Claude Code would send every prompt to its own service then, whatever the user chose. */
static void nothing_is_started_without_the_front_doors_address(const cJSON *launches) {
    static const struct {
        int is_missing;
        const char *why;
        const char *address;
        const char *said;
    } CASES[] = {
        {1, "it ended", "http://127.0.0.1:1", "claude-code-proxy, which Claude Code is reached through, is not running, "
                                              "so nothing was started: it ended"},
        {1, NULL, NULL, "claude-code-proxy, which Claude Code is reached through, is not running, so nothing was started"},
        {0, NULL, NULL, "claude-code-proxy runs and declares no port Claude Code could reach it at, so nothing was started"},
        {0, NULL, "http://127.0.0.1:1",
         "claude-code-proxy asks for the secret of this session, which cannot be read, so nothing was started"},
    };
    const cJSON *recorded = cJSON_GetArrayItem(launches, 0);
    for (size_t index = 0; index < sizeof CASES / sizeof *CASES; index++) {
        recorded_door door = {0};
        claude_session session = session_of(recorded, &door, member(recorded, "environment"));
        claude_models models;
        cJSON *refusal = NULL;
        session.is_door_missing = CASES[index].is_missing;
        session.why_door_is_missing = CASES[index].why;
        session.address = CASES[index].address;
        session.door.asked_address = CASES[index].is_missing ? "http://127.0.0.1:1" : NULL;
        CHECK(claude_environment(&session, &models, &refusal) == NULL);
        check_text(json_text(refusal, "message"), CASES[index].said, "the refusal");
        cJSON_Delete(refusal);
        claude_models_end(&models);
    }
}

static cJSON *provider_listing(void) {
    return cJSON_Parse("{\"listing\": [{\"id\": \"late-model\", \"max_input_tokens\": 64000, \"max_tokens\": 8000}], "
                       "\"tiers\": {\"opus\": \"late-model\"}, \"settings\": {}, \"hasProvider\": true, "
                       "\"authorization\": \"Bearer placeholder\", "
                       "\"modelMap\": {\"opus\": [{\"provider\": \"late\", \"model\": \"late-model\"}]}}");
}

/** A model alpha and beta both offer, each in a size of its own, which the front door lists by its full ids. */
static cJSON *listing_of_two(void) {
    return cJSON_Parse("{\"listing\": [{\"id\": \"alpha:twin\", \"max_input_tokens\": 64000, \"max_tokens\": 8000}, "
                       "{\"id\": \"beta:twin\", \"max_input_tokens\": 500000, \"max_tokens\": 32000}], "
                       "\"tiers\": {\"opus\": \"beta:twin\", \"sonnet\": \"beta:twin\", \"haiku\": \"beta:twin\", \"fable\": \"beta:twin\"}, "
                       "\"settings\": {}, \"hasProvider\": true, \"authorization\": \"Bearer placeholder\", "
                       "\"modelMap\": {\"opus\": [{\"provider\": \"beta\", \"model\": \"twin\"}]}}");
}

/** A provider that was slow at the start has listed its models by the end, and the next start knows them. */
static void expect_learned(cJSON *listed, const char *expected_sizes) {
    cJSON *silent = cJSON_Duplicate(listed, 1);
    cJSON *users = cJSON_CreateObject();
    cJSON *none = cJSON_CreateObject();
    cJSON *expected = cJSON_Parse(expected_sizes);
    cJSON *refusal = NULL;
    recorded_door door;
    claude_models models;
    cJSON_ReplaceItemInObjectCaseSensitive(silent, "listing", cJSON_CreateArray());
    open_door(silent, &door);
    claude_session session = session_of(silent, &door, users);
    session.providers.awaited = "late";
    keep_sizes(session.cache, LAUNCHED, none);
    cJSON_Delete(claude_environment(&session, &models, &refusal));
    CHECK(refusal == NULL && !models.is_whole);
    spisor_memory_release(close_door(&door));
    open_door(listed, &door);
    session = session_of(listed, &door, users);
    claude_learn_sizes(&session, &models);
    cJSON *kept = known_sizes(session.cache, LAUNCHED);
    expect_json(kept, expected, "the sizes kept", "learned at the end");
    cJSON_Delete(kept);
    claude_models_end(&models);
    spisor_memory_release(close_door(&door));
    cJSON_Delete(expected);
    cJSON_Delete(none);
    cJSON_Delete(users);
    cJSON_Delete(silent);
    cJSON_Delete(listed);
}

static void what_a_late_provider_offers_is_learned_for_the_next_start(void) {
    expect_learned(provider_listing(), "{\"late-model\": {\"window\": 64000, \"output\": 8000}}");
    expect_learned(listing_of_two(), "{\"beta:twin\": {\"window\": 500000, \"output\": 32000}}");
}

/** Expects a map the front door answers every tier from, with a model of 64000 tokens, to limit the session to that. */
static void expect_limited_by(const char *slot) {
    char text[1024];
    snprintf(text, sizeof text,
             "{\"listing\": [{\"id\": \"small-model\", \"max_input_tokens\": 64000, \"max_tokens\": 8000}], "
             "\"tiers\": {\"opus\": \"small-model\", \"sonnet\": \"small-model\", \"haiku\": \"small-model\", \"fable\": \"small-model\"}, "
             "\"settings\": {}, \"hasProvider\": true, \"authorization\": \"Bearer placeholder\", "
             "\"modelMap\": {\"%s\": [{\"provider\": \"p\", \"model\": \"small-model\"}]}}", slot);
    cJSON *recorded = cJSON_Parse(text);
    cJSON *users = cJSON_CreateObject();
    cJSON *none = cJSON_CreateObject();
    cJSON *refusal = NULL;
    recorded_door door;
    claude_models models;
    open_door(recorded, &door);
    claude_session session = session_of(recorded, &door, users);
    keep_sizes(session.cache, LAUNCHED, none);
    cJSON *environment = claude_environment(&session, &models, &refusal);
    const char *window = spisor_program_variable(environment, CLAUDE_WINDOW_VARIABLE);
    const char *shown = spisor_program_variable(environment, CLAUDE_TIERS[0].name_variable);
    CHECK(refusal == NULL);
    check_text(window == NULL ? "none" : window, "64000", slot);
    check_text(shown == NULL ? "none" : shown, "small-model", slot);
    claude_models_end(&models);
    cJSON_Delete(environment);
    spisor_memory_release(close_door(&door));
    cJSON_Delete(none);
    cJSON_Delete(users);
    cJSON_Delete(recorded);
}

/** The front door takes the first slot with a model for every tier nobody mapped, and a slot's name in any case. */
static void a_slot_only_the_front_door_knows_limits_the_session(void) {
    expect_limited_by("mythos");
    expect_limited_by("Default");
}

static void a_model_two_providers_offer_counts_with_the_size_its_own_states(void) {
    cJSON *recorded = listing_of_two();
    cJSON *users = cJSON_CreateObject();
    cJSON *none = cJSON_CreateObject();
    cJSON *expected = cJSON_Parse("{\"beta:twin\": {\"window\": 500000, \"output\": 32000}}");
    cJSON *refusal = NULL;
    recorded_door door;
    claude_models models;
    open_door(recorded, &door);
    claude_session session = session_of(recorded, &door, users);
    keep_sizes(session.cache, LAUNCHED, none);
    cJSON *environment = claude_environment(&session, &models, &refusal);
    const char *window = spisor_program_variable(environment, CLAUDE_WINDOW_VARIABLE);
    check_text(window == NULL ? "none" : window, "500000", "the context of beta's");
    check_text(spisor_program_variable(environment, CLAUDE_TIERS[0].name_variable), "twin", "what is shown");
    CHECK(cJSON_GetArraySize(models.lines) == 0);
    cJSON *kept = known_sizes(session.cache, LAUNCHED);
    expect_json(kept, expected, "the sizes kept", "two providers");
    cJSON_Delete(kept);
    claude_models_end(&models);
    cJSON_Delete(environment);
    spisor_memory_release(close_door(&door));
    cJSON_Delete(expected);
    cJSON_Delete(none);
    cJSON_Delete(users);
    cJSON_Delete(recorded);
}

/** alpha is slow and beta alone lists a larger `twin`, so what was known of alpha's counts and is kept. */
static void what_is_known_of_a_model_survives_another_of_its_name(void) {
    cJSON *recorded = listing_of_two();
    cJSON *users = cJSON_CreateObject();
    cJSON *expected = cJSON_Parse("{\"beta:twin\": {\"window\": 64000, \"output\": 8000}}");
    cJSON *refusal = NULL;
    recorded_door door;
    claude_models models;
    cJSON_ReplaceItemInObjectCaseSensitive(recorded, "listing", cJSON_Parse("[{\"id\": \"twin\", \"max_input_tokens\": 500000, \"max_tokens\": 32000}]"));
    open_door(recorded, &door);
    claude_session session = session_of(recorded, &door, users);
    keep_sizes(session.cache, LAUNCHED, expected);
    cJSON *environment = claude_environment(&session, &models, &refusal);
    const char *window = spisor_program_variable(environment, CLAUDE_WINDOW_VARIABLE);
    check_text(window == NULL ? "none" : window, "64000", "the smaller context");
    CHECK(cJSON_GetArraySize(models.lines) == 1);
    CHECK(models.lines->child != NULL && strstr(models.lines->child->valuestring, "so the smaller context counts") != NULL);
    cJSON *kept = known_sizes(session.cache, LAUNCHED);
    expect_json(kept, expected, "the sizes kept", "one of two providers");
    cJSON_Delete(kept);
    claude_models_end(&models);
    cJSON_Delete(environment);
    spisor_memory_release(close_door(&door));
    cJSON_Delete(expected);
    cJSON_Delete(users);
    cJSON_Delete(recorded);
}

/** Expects the first recorded launch, with these variables and files of the user's instead, to start with `expected`. */
static void expect_started_with(const cJSON *launches, const char *environment, const char *files, const char *expected) {
    cJSON *launch = cJSON_Duplicate(cJSON_GetArrayItem(launches, 0), 1);
    cJSON_ReplaceItemInObjectCaseSensitive(launch, "environment", cJSON_Parse(environment));
    cJSON_ReplaceItemInObjectCaseSensitive(launch, "files", cJSON_Parse(files));
    cJSON_ReplaceItemInObjectCaseSensitive(cJSON_GetObjectItemCaseSensitive(launch, "expected"), "environment",
                                           cJSON_Parse(expected));
    expect_as_recorded(launch, 0, NULL, environment);
    cJSON_Delete(launch);
}

/** Claude Code takes the token variable before any other login, so the placeholder there would shut out the user's own. */
static void a_login_of_the_users_stays_the_only_one(const cJSON *launches) {
    const char *key = "{\"" CLAUDE_STATE_FILE "\": {\"primaryApiKey\": \"invented-key\"}}";
    expect_started_with(launches, "{\"CLAUDE_CODE_OAUTH_TOKEN\": \"invented-login\"}", "{}",
                        "{\"CLAUDE_CODE_OAUTH_TOKEN\": \"invented-login\"}");
    expect_started_with(launches, "{}", key, "{}");
}

static void an_address_the_front_door_passes_on_to_gives_way_to_it(const cJSON *launches) {
    const char *own_token = "{\"ANTHROPIC_AUTH_TOKEN\": \"invented-token\"}";
    expect_started_with(launches, "{\"ANTHROPIC_BASE_URL\": \"https://api.example/\", \"ANTHROPIC_AUTH_TOKEN\": \"invented-token\"}",
                        "{}", own_token);
}

static void nothing_is_started_when_the_users_token_is_for_another_address(void) {
    cJSON *recorded = provider_listing();
    cJSON *users = cJSON_Parse("{\"ANTHROPIC_BASE_URL\": \"https://gateway.example\", \"ANTHROPIC_AUTH_TOKEN\": \"invented-token\"}");
    recorded_door door = {.address = "http://127.0.0.1:1", .asked_address = "http://127.0.0.1:1" SECRET};
    claude_session session = session_of(recorded, &door, users);
    claude_models models;
    cJSON *refusal = NULL;
    CHECK(claude_environment(&session, &models, &refusal) == NULL);
    CHECK(refusal != NULL && strstr(json_text(refusal, "message"), "https://gateway.example") != NULL);
    cJSON_Delete(refusal);
    claude_models_end(&models);
    cJSON_Delete(users);
    cJSON_Delete(recorded);
}

/** Windows holds one variable whatever its case, so a second one beside it would leave open which of the two counts. */
static void a_variable_the_user_named_in_another_case_is_theirs_where_the_system_takes_it(void) {
    cJSON *recorded = provider_listing();
    cJSON *users = cJSON_Parse("{\"Claude_Code_Max_Context_Tokens\": \"50000\", \"Anthropic_Default_Opus_Model\": \"mine\", \"Anthropic_Auth_Token\": \"invented-token\"}");
    recorded_door door;
    claude_models models;
    cJSON *refusal = NULL;
    open_door(recorded, &door);
    claude_session session = session_of(recorded, &door, users);
    cJSON *environment = claude_environment(&session, &models, &refusal);
    CHECK(refusal == NULL);
    check_text(spisor_program_variable(environment, CLAUDE_WINDOW_VARIABLE), IS_WINDOWS ? "50000" : "64000", "the window");
    check_text(spisor_program_variable(environment, CLAUDE_TOKEN_VARIABLE), IS_WINDOWS ? "invented-token" : "placeholder", "the token");
    CHECK((member(environment, CLAUDE_WINDOW_VARIABLE) == NULL) == IS_WINDOWS);
    CHECK((member(environment, "Anthropic_Default_Opus_Model") == NULL) == IS_WINDOWS);
    CHECK((member(environment, CLAUDE_TOKEN_VARIABLE) == NULL) == IS_WINDOWS);
    claude_models_end(&models);
    cJSON_Delete(environment);
    spisor_memory_release(close_door(&door));
    cJSON_Delete(users);
    cJSON_Delete(recorded);
}

int main(void) {
    spisor_json_file_state state = SPISOR_JSON_FILE_UNREADABLE;
    cJSON *launches = spisor_read_json_file(RECORDED_PATH, &state);
    CHECK(cJSON_IsArray(launches));
    every_recorded_launch_starts_claude_code_as_it_did_but_for_the_departures(launches);
    on_a_mac_an_account_alone_is_a_login_as_it_was(launches);
    on_a_mac_an_account_stays_a_login_whatever_the_file_says(launches);
    nothing_is_started_without_the_front_doors_address(launches);
    what_a_late_provider_offers_is_learned_for_the_next_start();
    a_slot_only_the_front_door_knows_limits_the_session();
    a_model_two_providers_offer_counts_with_the_size_its_own_states();
    what_is_known_of_a_model_survives_another_of_its_name();
    a_login_of_the_users_stays_the_only_one(launches);
    an_address_the_front_door_passes_on_to_gives_way_to_it(launches);
    nothing_is_started_when_the_users_token_is_for_another_address();
    a_variable_the_user_named_in_another_case_is_theirs_where_the_system_takes_it();
    cJSON_Delete(launches);
    return check_summary("environment_test");
}
