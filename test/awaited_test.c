#include <stdio.h>

#include "check.h"
#include "environment/awaited.h"

/**
 * @file
 * A provider that is late joins a session that already runs, so what the launch settles without it says so, and what it
 * offered before counts.
 */

#define STANDARD                                                                                                  \
    "{\"application\": {\"proxy\": {\"modelVariables\": {\"window\": " \
    "{\"variable\": \"ACME_WINDOW\", \"member\": \"size\", \"assumed\": 60000}}}}}"

static void expect_counted(const char *known_json, const char *fallback, const char *expected_ids, int assumes) {
    cJSON *listing = cJSON_Parse("{\"data\": [{\"id\": \"here\", \"size\": 200000}]}");
    cJSON *known = cJSON_Parse(known_json);
    cJSON *expected = cJSON_Parse(expected_ids);
    model_sizes sizes = {listing, known};
    session_models models = {cJSON_Parse("[\"here\"]"), fallback, 0, "far", 0, 0, 0, NULL, NULL};
    CHECK(count_awaited_models(&sizes, &models));
    CHECK(cJSON_Compare(models.ids, expected, 1));
    CHECK(models.assumes == assumes);
    cJSON_Delete(models.ids);
    cJSON_Delete(expected);
    cJSON_Delete(known);
    cJSON_Delete(listing);
}

static void what_an_awaited_provider_offered_before_counts_else_a_size_is_assumed(void) {
    expect_counted("{\"far-model\": {\"window\": 64000, \"output\": 0}, \"here\": {\"window\": 200000, \"output\": 0}}", NULL,
                   "[\"here\", \"far-model\"]", 0);
    expect_counted("{\"here\": {\"window\": 200000, \"output\": 0}}", NULL, "[\"here\"]", 1);
    expect_counted("{}", "here", "[\"here\"]", 0);
}

static void expect_line(session_models models, const char *window, const char *expected) {
    char environment_json[64];
    snprintf(environment_json, sizeof environment_json, "{\"ACME_WINDOW\": \"%s\"}", window);
    cJSON *environment = cJSON_Parse(environment_json);
    cJSON *standard = cJSON_Parse(STANDARD);
    cJSON *warnings = cJSON_Parse("[\"another\"]");
    session_facts facts = {&models, "the setting map of door", {NULL, NULL}, "http://127.0.0.1:9", 1, NULL, 0};
    CHECK(warn_of_awaited(environment, standard, &facts, warnings));
    CHECK(cJSON_GetArraySize(warnings) == (expected == NULL ? 1 : 2));
    check_text(cJSON_GetStringValue(cJSON_GetArrayItem(warnings, 0)), expected == NULL ? "another" : expected, window);
    cJSON_Delete(warnings);
    cJSON_Delete(standard);
    cJSON_Delete(environment);
}

static void the_user_is_told_what_is_decided_later_and_what_is_settled(void) {
    expect_line((session_models){NULL, NULL, 0, "far", 1, 0, 0, NULL, NULL}, "64000",
                "far may still join this session and nothing is mapped, so which model answers a tier is decided at every "
                "request, while the context counts as 64000 tokens throughout: to settle it, map a tier in the setting map of door");
    expect_line((session_models){NULL, NULL, 0, "far", 1, 0, 1, NULL, NULL}, "60000",
                "far may still join this session and nothing is mapped, so which model answers a tier is decided at every "
                "request, while the context counts as 60000 tokens throughout, assumed because the size of what far offers is "
                "not known yet: to settle it, map a tier in the setting map of door");
    expect_line((session_models){NULL, NULL, 0, "far", 1, 0, 1, NULL, NULL}, "50000",
                "far may still join this session and nothing is mapped, so which model answers a tier is decided at every "
                "request, while the context counts as 50000 tokens throughout: to settle it, map a tier in the setting map of door");
    expect_line((session_models){NULL, "mine", 0, "far", 0, 1, 0, NULL, NULL}, "64000",
                "far may still join this session, but each tier you did not map stays with the model that answers it now: to "
                "choose another, map it in the setting map of door");
    expect_line((session_models){NULL, NULL, 1, "far", 0, 0, 1, NULL, NULL}, "64000", NULL);
    expect_line((session_models){NULL, NULL, 0, NULL, 0, 0, 0, NULL, NULL}, "64000", NULL);
    cJSON *beside = cJSON_Parse("{\"opus\": [\"far-model\"]}");
    cJSON *alone = cJSON_Parse("{\"opus\": []}");
    expect_line((session_models){NULL, NULL, 1, "far", 0, 0, 0, beside, NULL}, "64000",
                "far is not there yet, so until it has joined your own login answers the models set to both: wait with your first "
                "prompt, or take the login out of the setting map of door");
    expect_line((session_models){NULL, NULL, 1, "far", 0, 0, 0, alone, NULL}, "64000", NULL);
    cJSON_Delete(alone);
    cJSON_Delete(beside);
}

int main(void) {
    what_an_awaited_provider_offered_before_counts_else_a_size_is_assumed();
    the_user_is_told_what_is_decided_later_and_what_is_settled();
    return check_summary("awaited_test");
}
