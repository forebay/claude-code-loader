#include <stdio.h>
#include <string.h>

#include "check.h"
#include "environment/listing.h"
#include "environment/tiers.h"
#include "http_fixture.h"
#include "spisor/allocation.h"

/**
 * @file
 * A tier the user mapped nothing to is handed its own name, and to show the model the front door says it answers it with, so
 * Claude Code knows whom it talks to, unless that is smaller than what the user mapped; what the user set, and what Claude Code's own
 * models answer, stays as it is.
 */


static http_route answering(const char *path, int status, const char *body) {
    return (http_route){path, status, "", body, strlen(body), HTTP_ROUTE_BODY_LENGTH, NULL, NULL, 0, 0};
}

static void expect_json_equal(const cJSON *actual, const char *expected_json, const char *label) {
    cJSON *expected = cJSON_Parse(expected_json);
    if (!cJSON_Compare(actual, expected, 1)) {
        char *printed = cJSON_PrintUnformatted(actual);
        fprintf(stderr, "%s: expected %s, got %s\n", label, expected_json, printed);
        cJSON_free(printed);
        check_failures++;
    }
    cJSON_Delete(expected);
}

static http_fixture *started_front_door(const http_route *routes, size_t count, char *address, size_t size) {
    http_fixture *front_door = http_fixture_start(routes, count);
    snprintf(address, size, "http://127.0.0.1:%u", (unsigned)http_fixture_port(front_door));
    return front_door;
}

/** Expects what a session with nothing mapped is handed over `given`, with `awaited` still to join. */
static void expect_tiers(session_models models, const http_route *routes, size_t count, const char *given,
                         const char *expected, const char *expected_ids, const char *label) {
    char address[64];
    http_fixture *front_door = started_front_door(routes, count, address, sizeof address);
    cJSON *environment = cJSON_Parse(given);
    model_sizes sizes = {NULL, NULL};
    int is_awaiting = models.awaited != NULL;
    int has_login = models.own_login != NULL;
    models.ids = cJSON_CreateArray();
    CHECK(add_unmapped_tiers(environment, address, &sizes, &models));
    expect_json_equal(environment, expected, label);
    expect_json_equal(models.ids, expected_ids, label);
    CHECK(models.has_own);
    CHECK(models.is_open == (is_awaiting && !has_login));
    CHECK(models.are_settled == (is_awaiting && has_login));
    char *asked = http_fixture_stop(front_door);
    CHECK(strstr(asked, "/v1/models/opus") == NULL);
    spisor_memory_release(asked);
    cJSON_Delete(models.ids);
    cJSON_Delete(environment);
}

#define NAMED(tier, asked, shown)                                                                                      \
    "\"ANTHROPIC_DEFAULT_" tier "_MODEL\": \"" asked "\", \"ANTHROPIC_DEFAULT_" tier "_MODEL_NAME\": \"" shown "\""
#define OPUS_SET "\"ANTHROPIC_DEFAULT_OPUS_MODEL\": \"mine\""

/** Whatever answers a tier now, the front door decides again at every request, once a provider that is late has joined. */
static void each_tier_left_out_is_handed_the_model_that_answers_it(void) {
    http_route own_haiku[3] = {answering("/v1/models/sonnet", 200, "{\"id\": \"local\", \"provider\": \"p\"}"),
                               answering("/v1/models/haiku", 200, "{\"id\": \"claude-haiku-5\"}"),
                               answering("/v1/models/fable", 404, "{\"id\": \"no\"}")};
    http_route unseen_fable[3] = {own_haiku[0], own_haiku[1],
                                  answering("/v1/models/fable", 200, "{\"id\": \"a\\u001b[2J\", \"provider\": \"p\"}")};
    session_models models = {0};
    session_models awaiting = {.awaited = "late"};
    const char *handed = "{" OPUS_SET ", " NAMED("SONNET", "sonnet", "local") "}";
    const char *left_open = "{" OPUS_SET ", " NAMED("SONNET", "sonnet", "sonnet") ", " NAMED("FABLE", "fable", "fable") "}";
    expect_tiers(models, own_haiku, 3, "{" OPUS_SET "}", handed, "[\"p:local\"]", "one answered with nothing");
    expect_tiers(models, unseen_fable, 3, "{" OPUS_SET "}", handed, "[\"p:local\"]", "one with what cannot be sent");
    expect_tiers(awaiting, own_haiku, 3, "{" OPUS_SET "}", left_open, "[\"p:local\"]", "while a provider may join");
}

/** A model of the provider p as the front door lists it, its other members to follow. */
#define LISTED(id) "{\"provider\": \"p\", \"id\": \"" id "\""

/** The model the tier `sonnet` is handed where the front door answers it with `model` and `limits` hold the session's. */
static void expect_handed(const char *limits, const char *awaited, const char *model, const char *expected, const char *shown) {
    char answer[96];
    char address[64];
    snprintf(answer, sizeof answer, "{\"id\": \"%s\", \"provider\": \"p\"}", model);
    http_route routes[1] = {answering("/v1/models/sonnet", 200, answer)};
    http_fixture *front_door = started_front_door(routes, 1, address, sizeof address);
    cJSON *environment = cJSON_Parse(limits);
    cJSON *listing = cJSON_Parse("{\"data\": [" LISTED("chosen") ", \"max_input_tokens\": 200000, \"max_tokens\": 8192}, "
                                 LISTED("larger") ", \"max_input_tokens\": 200000, \"max_tokens\": 8192}, "
                                 LISTED("narrow") ", \"max_input_tokens\": 199999}, "
                                 LISTED("terse") ", \"max_input_tokens\": 1000000, \"max_tokens\": 8191}, "
                                 LISTED("open") ", \"max_input_tokens\": 1000000}, "
                                 LISTED("silent") "}, " LISTED("spare") ", \"max_input_tokens\": 1000}]}");
    model_sizes sizes = {listing, NULL};
    session_models models = {cJSON_Parse("[\"p:chosen\", \"p:spare\"]"), "p:chosen", 0, awaited, 0, 0, 0, NULL, "opus"};
    CHECK(add_unmapped_tiers(environment, address, &sizes, &models));
    const char *handed = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(environment, "ANTHROPIC_DEFAULT_SONNET_MODEL"));
    const char *named = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(environment, "ANTHROPIC_DEFAULT_SONNET_MODEL_NAME"));
    check_text(handed == NULL ? "none" : handed, expected, model);
    check_text(named == NULL ? "none" : named, shown, model);
    expect_json_equal(models.ids, "[\"p:chosen\", \"p:spare\"]", "only what the user mapped");
    CHECK(!models.is_open && models.are_settled == (handed != NULL && awaited != NULL));
    cJSON_Delete(models.ids);
    cJSON_Delete(listing);
    cJSON_Delete(environment);
    spisor_memory_release(http_fixture_stop(front_door));
}

static void a_model_nobody_mapped_answers_only_when_it_reaches_the_limits_of_the_session(void) {
    const char *window = "{\"CLAUDE_CODE_MAX_CONTEXT_TOKENS\": \"200000\"}";
    expect_handed(window, NULL, "larger", "sonnet", "larger");
    expect_handed(window, NULL, "open", "sonnet", "open");
    expect_handed(window, NULL, "chosen", "sonnet", "chosen");
    expect_handed(window, NULL, "spare", "sonnet", "spare");
    expect_handed(window, NULL, "narrow", "opus", "chosen");
    expect_handed(window, NULL, "terse", "opus", "chosen");
    expect_handed(window, NULL, "silent", "opus", "chosen");
    expect_handed(window, NULL, "unlisted", "opus", "chosen");
    expect_handed(window, NULL, "claude-own", "none", "none");
    expect_handed("{\"CLAUDE_CODE_MAX_CONTEXT_TOKENS\": \"64k\", \"CLAUDE_CODE_MAX_OUTPUT_TOKENS\": \"4000\"}", NULL, "terse", "sonnet", "terse");
    expect_handed("{\"CLAUDE_CODE_MAX_CONTEXT_TOKENS\": \"64k\", \"CLAUDE_CODE_MAX_OUTPUT_TOKENS\": \"8192\"}", NULL, "terse", "opus", "chosen");
    expect_handed("{\"CLAUDE_CODE_MAX_CONTEXT_TOKENS\": \"64kb\"}", NULL, "larger", "opus", "chosen");
}

/** What answers the tier now need not once another provider joined, which may be smaller than the session's limits. */
static void a_tier_nobody_mapped_keeps_the_model_that_answers_it_while_a_provider_is_awaited(void) {
    const char *window = "{\"CLAUDE_CODE_MAX_CONTEXT_TOKENS\": \"200000\"}";
    expect_handed(window, "late", "larger", "p:larger", "larger");
    expect_handed(window, "late", "p:larger", "p:larger", "larger");
    expect_handed(window, "late", "spare", "p:spare", "spare");
    expect_handed(window, "late", "chosen", "opus", "chosen");
    expect_handed(window, "late", "narrow", "opus", "chosen");
}

/** A tier that may reach the own login keeps Claude Code's name for it, the only one that login answers. */
static void a_tier_that_may_reach_the_own_login_is_left_to_claude_code(void) {
    http_route routes[1] = {answering("/v1/models/sonnet", 200, "{\"id\": \"local\", \"provider\": \"p\"}")};
    cJSON *opus = cJSON_Parse("{\"opus\": []}");
    cJSON *every = cJSON_Parse("{\"default\": []}");
    session_models beside = {.own_login = opus};
    session_models awaiting = {.own_login = opus, .awaited = "late"};
    session_models everywhere = {.own_login = every};
    expect_tiers(beside, routes, 1, "{}", "{" NAMED("SONNET", "sonnet", "local") "}", "[\"p:local\"]", "its own slot");
    expect_tiers(awaiting, routes, 1, "{}", "{" NAMED("SONNET", "p:local", "local") "}", "[\"p:local\"]",
                 "no tier under its own name while a provider is late");
    expect_tiers(everywhere, routes, 1, "{}", "{}", "[]", "the default slot answers every tier left out");
    cJSON_Delete(every);
    cJSON_Delete(opus);
}

static void with_no_provider_there_yet_every_tier_is_left_open_unasked(void) {
    cJSON *environment = cJSON_Parse("{" OPUS_SET "}");
    model_sizes sizes = {NULL, NULL};
    session_models models = {.ids = cJSON_CreateArray(), .awaited = "late"};
    CHECK(add_unmapped_tiers(environment, NULL, &sizes, &models));
    expect_json_equal(environment,
                      "{" OPUS_SET ", " NAMED("SONNET", "sonnet", "sonnet") ", " NAMED("HAIKU", "haiku", "haiku") ", "
                      NAMED("FABLE", "fable", "fable") "}", "each tier under its own name");
    CHECK(models.is_open && cJSON_GetArraySize(models.ids) == 0);
    cJSON_Delete(models.ids);
    cJSON_Delete(environment);
}

static void expect_listing(int status, const char *body, int is_listed, const char *label) {
    char address[64];
    http_route routes[1] = {answering("/v1/models", status, body)};
    http_fixture *front_door = started_front_door(routes, 1, address, sizeof address);
    cJSON *listing = front_door_listing(address, 5000);
    if ((listed_model(listing, "p:a") != NULL) != is_listed || (!is_listed && listing != NULL)) {
        fprintf(stderr, "%s\n", label);
        check_failures++;
    }
    cJSON_Delete(listing);
    spisor_memory_release(http_fixture_stop(front_door));
}

static void a_listing_is_read_only_from_a_success_holding_json(void) {
    expect_listing(200, "{\"data\": [{\"provider\": \"p\", \"id\": \"a\"}]}", 1, "a success");
    expect_listing(503, "{\"data\": [{\"provider\": \"p\", \"id\": \"a\"}]}", 0, "a front door that is busy");
    expect_listing(200, "no json", 0, "no json");
}

int main(void) {
    a_tier_that_may_reach_the_own_login_is_left_to_claude_code();
    with_no_provider_there_yet_every_tier_is_left_open_unasked();
    a_model_nobody_mapped_answers_only_when_it_reaches_the_limits_of_the_session();
    a_tier_nobody_mapped_keeps_the_model_that_answers_it_while_a_provider_is_awaited();
    each_tier_left_out_is_handed_the_model_that_answers_it();
    a_listing_is_read_only_from_a_success_holding_json();
    return check_summary("tiers_test");
}
