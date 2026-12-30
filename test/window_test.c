#include <stdio.h>
#include <string.h>

#include "check.h"
#include "environment/window.h"

/**
 * @file
 * The window Claude Code is told is the smallest of the mapped models: one number serves every model of a session,
 * and a larger one would overflow the smallest. A size nobody told is a guess that is always said, with why.
 */

/** A model of the provider p as the front door lists it, its other members to follow. */
#define LISTED(id) "{\"provider\": \"p\", \"id\": \"" id "\""
#define LISTING                                                                                                       \
    "{\"data\": [" LISTED("big") ", \"max_input_tokens\": 1000000}, "                                                  \
    LISTED("small") ", \"max_input_tokens\": 32000, \"max_tokens\": 4096}, " LISTED("middle") ", \"max_input_tokens\": 128000}, " \
    LISTED("silent") ", \"max_tokens\": 8192}, " LISTED("zero") ", \"max_input_tokens\": 0}]}"
#define KNOWN                                                                                                   \
    "{\"late:slow\": {\"window\": 64000, \"output\": 5000}, \"p:silent\": {\"window\": 1000, \"output\": 1}, "         \
    "\"p:middle\": {\"window\": 7, \"output\": 0}, \"p:gone\": {\"window\": 3, \"output\": 0}}"
#define UNSTATED(id)                                                                                            \
    "the provider of " id " does not say how large its context is, so 200000 tokens are assumed: state the real " \
       "size in the settings of the provider that offers it, or set CLAUDE_CODE_MAX_CONTEXT_TOKENS"

static void expect_smallest(const char *listing_json, const char *mapped_json, smallest_model expected,
                            const char *warned) {
    cJSON *warnings = cJSON_CreateArray();
    cJSON *mapped = cJSON_Parse(mapped_json);
    cJSON *listing = listing_json == NULL ? NULL : cJSON_Parse(listing_json);
    cJSON *known = cJSON_Parse(KNOWN);
    model_sizes sizes = {listing, known};
    smallest_model found;
    CHECK(smallest_window(&sizes, mapped, &found, warnings));
    if (found.window != expected.window || found.output != expected.output) {
        fprintf(stderr, "%s: expected %.0f and %.0f, got %.0f and %.0f\n", mapped_json, expected.window, expected.output,
                found.window, found.output);
        check_failures++;
    }
    CHECK((expected.id == NULL) == (found.id == NULL));
    CHECK(expected.id == NULL || found.id == NULL || check_text(found.id, expected.id, mapped_json));
    CHECK(cJSON_GetArraySize(warnings) == (warned == NULL ? 0 : 1));
    if (warned != NULL) {
        check_text(cJSON_GetStringValue(cJSON_GetArrayItem(warnings, 0)), warned, mapped_json);
    }
    cJSON_Delete(known);
    cJSON_Delete(listing);
    cJSON_Delete(mapped);
    cJSON_Delete(warnings);
}

static void the_smallest_window_of_the_mapped_models_is_found(void) {
    expect_smallest(LISTING, "[\"p:big\", \"p:middle\"]", (smallest_model){"p:middle", 128000, 0}, NULL);
    expect_smallest(LISTING, "[\"p:small\", \"p:big\", \"p:middle\"]", (smallest_model){"p:small", 32000, 4096}, NULL);
    expect_smallest(LISTING, "[]", (smallest_model){NULL, 0, 0}, NULL);
}

static void a_model_whose_provider_states_no_window_counts_with_the_assumed_one_and_is_named(void) {
    expect_smallest(LISTING, "[\"p:silent\", \"p:middle\"]", (smallest_model){"p:middle", 128000, 0}, UNSTATED("p:silent"));
    expect_smallest(LISTING, "[\"p:big\", \"p:silent\"]", (smallest_model){"p:silent", 200000, 8192}, UNSTATED("p:silent"));
    expect_smallest(LISTING, "[\"p:zero\"]", (smallest_model){"p:zero", 200000, 0}, UNSTATED("p:zero"));
}

/** A provider that has not listed its models yet states nothing, which is no advice to state a size. */
static void a_model_nobody_listed_yet_counts_as_it_did_or_with_the_assumed_window_and_says_which(void) {
    expect_smallest(LISTING, "[\"p:big\", \"late:slow\"]", (smallest_model){"late:slow", 64000, 5000},
                    "no provider has listed late:slow so far, so its context counts as the 64000 tokens it had "
                    "at an earlier start");
    expect_smallest(LISTING, "[\"p:gone\"]", (smallest_model){"p:gone", 200000, 0},
                    "no provider has listed p:gone so far, because one is slow or none offers it, so a "
                    "context of 200000 tokens is assumed until a start finds it listed: check the model map, start again, "
                    "or set CLAUDE_CODE_MAX_CONTEXT_TOKENS");
}

/** Two providers may offer one id in two sizes, so another's says nothing of the one asked for, however the listing names it. */
static void only_the_provider_named_says_how_large_its_model_is(void) {
    const char *both = "{\"data\": [{\"provider\": \"p\", \"id\": \"p:slow\", \"max_input_tokens\": 500000}, "
                       "{\"provider\": \"late\", \"id\": \"late:slow\", \"max_input_tokens\": 300000}]}";
    const char *other = "{\"data\": [" LISTED("slow") ", \"max_input_tokens\": 500000}]}";
    const char *nobody = "{\"data\": [{\"id\": \"slow\", \"max_input_tokens\": 500000}]}";
    const char *kept = "no provider has listed late:slow so far, so its context counts as the 64000 tokens it had at an earlier start";
    expect_smallest(both, "[\"late:slow\"]", (smallest_model){"late:slow", 300000, 0}, NULL);
    expect_smallest(both, "[\"p:slow\"]", (smallest_model){"p:slow", 500000, 0}, NULL);
    expect_smallest(other, "[\"p:slow\"]", (smallest_model){"p:slow", 500000, 0}, NULL);
    expect_smallest(other, "[\"late:slow\"]", (smallest_model){"late:slow", 64000, 5000}, kept);
    expect_smallest(nobody, "[\"late:slow\"]", (smallest_model){"late:slow", 64000, 5000}, kept);
}

/** What it offered at an earlier start is no answer to what it says now. */
static void a_model_its_provider_no_longer_lists_counts_with_the_assumed_window(void) {
    expect_smallest("{\"data\": [{\"provider\": \"late\", \"id\": \"new\", \"max_input_tokens\": 500000}]}", "[\"late:slow\"]",
                    (smallest_model){"late:slow", 200000, 0},
                    "no provider has listed late:slow so far, because one is slow or none offers it, so a context of 200000 "
                    "tokens is assumed until a start finds it listed: check the model map, start again, or set "
                    "CLAUDE_CODE_MAX_CONTEXT_TOKENS");
}

/** What it had still counts, and that it is misspelt is what the user can mend. */
static void a_provider_listed_in_another_case_since_is_named_with_the_size_it_had(void) {
    expect_smallest("{\"data\": [{\"provider\": \"LATE\", \"id\": \"slow\", \"max_input_tokens\": 500000}]}", "[\"late:slow\"]",
                    (smallest_model){"late:slow", 64000, 5000},
                    "the provider of late:slow is listed as LATE, so nobody answers for that model and a context of 64000 tokens "
                    "counts: write the provider in the model map as it is listed");
}

/** The front door tells providers apart by case, so a prompt for such a model reaches nobody. */
static void a_provider_mapped_in_another_case_is_named_as_it_is_listed(void) {
    expect_smallest(LISTING, "[\"P:big\"]", (smallest_model){"P:big", 200000, 0},
                    "the provider of P:big is listed as p, so nobody answers for that model and a context of 200000 tokens "
                    "counts: write the provider in the model map as it is listed");
}

static void with_no_listing_every_model_counts_so_without_a_line_of_its_own(void) {
    expect_smallest(NULL, "[\"p:big\", \"p:small\"]", (smallest_model){"p:big", 200000, 0}, NULL);
    expect_smallest(NULL, "[\"p:big\", \"late:slow\"]", (smallest_model){"late:slow", 64000, 5000}, NULL);
}

/** The file holding them can be damaged and still read, and no such number may reach Claude Code. */
static void a_known_size_no_model_can_have_is_as_good_as_none(void) {
    const char *sizes[] = {"\"window\": 1e300, \"output\": 0", "\"window\": 3, \"output\": 0",
                           "\"window\": -5, \"output\": 0", "\"window\": 64000.5, \"output\": 0",
                           "\"window\": \"64000\", \"output\": 0", "\"window\": 64000, \"output\": 1e300",
                           "\"window\": 64000, \"output\": 0.5", "\"window\": 64000, \"output\": -1", "\"window\": 64000"};
    for (size_t index = 0; index < sizeof sizes / sizeof sizes[0]; index++) {
        char known_json[128];
        snprintf(known_json, sizeof known_json, "{\"p:m\": {%s}}", sizes[index]);
        cJSON *known = cJSON_Parse(known_json);
        model_sizes given = {NULL, known};
        cJSON *mapped = cJSON_Parse("[\"p:m\"]");
        cJSON *warnings = cJSON_CreateArray();
        smallest_model found;
        CHECK(told_size(&given, "p:m").window == 0);
        CHECK(smallest_window(&given, mapped, &found, warnings));
        if (found.window != 200000 || found.output != 0) {
            fprintf(stderr, "%s: got %.0f and %.0f\n", sizes[index], found.window, found.output);
            check_failures++;
        }
        cJSON_Delete(warnings);
        cJSON_Delete(mapped);
        cJSON_Delete(known);
    }
}

static void a_told_size_is_the_listed_one_else_the_known_one(void) {
    cJSON *listing = cJSON_Parse(LISTING);
    cJSON *known = cJSON_Parse(KNOWN);
    model_sizes sizes = {listing, known};
    smallest_model small = told_size(&sizes, "p:small");
    smallest_model slow = told_size(&sizes, "late:slow");
    CHECK(small.window == 32000 && small.output == 4096);
    CHECK(slow.window == 64000 && slow.output == 5000);
    CHECK(told_size(&sizes, "p:silent").window == 0);
    cJSON_Delete(known);
    cJSON_Delete(listing);
}

static void expect_noted(const char *mapped_json, const char *expected_json, int expected_change, int expected_whole) {
    cJSON *listing = cJSON_Parse(LISTING);
    cJSON *mapped = cJSON_Parse(mapped_json);
    cJSON *known = cJSON_Parse(KNOWN);
    cJSON *expected = cJSON_Parse(expected_json);
    int is_changed = -1;
    int is_whole = -1;
    CHECK(note_sizes(listing, mapped, known, &is_changed, &is_whole));
    if (!cJSON_Compare(known, expected, 1) || is_changed != expected_change || is_whole != expected_whole) {
        char *noted = cJSON_PrintUnformatted(known);
        fprintf(stderr, "%s: noted %s, changed %d, whole %d\n", mapped_json, noted, is_changed, is_whole);
        cJSON_free(noted);
        check_failures++;
    }
    cJSON_Delete(expected);
    cJSON_Delete(known);
    cJSON_Delete(mapped);
    cJSON_Delete(listing);
}

static void a_listed_size_is_noted_one_no_longer_stated_forgotten_and_one_not_listed_kept(void) {
    expect_noted("[\"p:small\", \"p:silent\", \"late:slow\"]",
                 "{\"late:slow\": {\"window\": 64000, \"output\": 5000}, \"p:middle\": {\"window\": 7, \"output\": 0}, "
                 "\"p:gone\": {\"window\": 3, \"output\": 0}, \"p:small\": {\"window\": 32000, \"output\": 4096}}",
                 1, 0);
    expect_noted("[\"p:zero\"]", KNOWN, 0, 1);
}

/** What a late provider offered before is what it is likely to offer once it joins. */
static void what_is_known_of_a_provider_that_listed_nothing_can_join(void) {
    cJSON *listing = cJSON_Parse(LISTING);
    cJSON *known = cJSON_Parse(KNOWN);
    cJSON *ids = cJSON_Parse("[\"p:big\"]");
    model_sizes sizes = {listing, known};
    CHECK(add_unlisted_known(&sizes, ids) == 1);
    CHECK(cJSON_GetArraySize(ids) == 2 && check_text(cJSON_GetStringValue(cJSON_GetArrayItem(ids, 1)), "late:slow", "joins"));
    CHECK(add_unlisted_known(&sizes, ids) == 1);
    CHECK(cJSON_GetArraySize(ids) == 2);
    cJSON_Delete(ids);
    cJSON_Delete(known);
    cJSON_Delete(listing);
}

static void expect_left(const char *mapped_json, int is_any_absent, int expected_forgot, const char *expected_json) {
    cJSON *listing = cJSON_Parse(LISTING);
    cJSON *known = cJSON_Parse(KNOWN);
    cJSON *mapped = cJSON_Parse(mapped_json);
    int forgot = forget_gone_sizes(known, listing, mapped, is_any_absent);
    cJSON *ids = ids_of_known(known);
    char *left = cJSON_PrintUnformatted(ids);
    CHECK(forgot == expected_forgot && !forget_gone_sizes(known, listing, mapped, is_any_absent));
    check_text(left, expected_json, mapped_json);
    cJSON_free(left);
    cJSON_Delete(ids);
    cJSON_Delete(mapped);
    cJSON_Delete(known);
    cJSON_Delete(listing);
}

/** A map of other models says nothing against a size, and a provider that is only slow none either. */
static void only_the_size_of_a_model_that_is_gone_is_forgotten(void) {
    expect_left("[]", 1, 1, "[\"late:slow\",\"p:silent\",\"p:middle\"]");
    expect_left("[\"p:gone\", \"late:slow\"]", 0, 1, "[\"late:slow\",\"p:silent\",\"p:middle\"]");
    expect_left("[\"p:big\"]", 0, 1, "[\"p:silent\",\"p:middle\"]");
}

int main(void) {
    only_the_size_of_a_model_that_is_gone_is_forgotten();
    what_is_known_of_a_provider_that_listed_nothing_can_join();
    a_known_size_no_model_can_have_is_as_good_as_none();
    a_told_size_is_the_listed_one_else_the_known_one();
    the_smallest_window_of_the_mapped_models_is_found();
    a_model_whose_provider_states_no_window_counts_with_the_assumed_one_and_is_named();
    a_model_nobody_listed_yet_counts_as_it_did_or_with_the_assumed_window_and_says_which();
    only_the_provider_named_says_how_large_its_model_is();
    a_model_its_provider_no_longer_lists_counts_with_the_assumed_window();
    a_provider_listed_in_another_case_since_is_named_with_the_size_it_had();
    a_provider_mapped_in_another_case_is_named_as_it_is_listed();
    with_no_listing_every_model_counts_so_without_a_line_of_its_own();
    a_listed_size_is_noted_one_no_longer_stated_forgotten_and_one_not_listed_kept();
    return check_summary("window_test");
}
