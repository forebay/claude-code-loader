#include <stdio.h>
#include <string.h>

#include "check.h"
#include "environment/models.h"
#include "front_door.h"
#include "text.h"

/**
 * @file
 * The user's model map is handed under the names Claude Code asks for a tier by, and a fault in it never stops a
 * launch: it is skipped with a line that says where.
 */

#define OPUS_ENTRY "[{\"provider\": \"p\", \"model\": \"m-opus\", \"name\": \"M Opus\"}]"

/** What a launch read of a map: the variables, what it learned and the lines for the user. */
typedef struct handed_map {
    cJSON *variables;
    mapped_models mapped;
    cJSON *lines;
} handed_map;

static handed_map read_map_as_listed(const char *map_json, const model_sizes *sizes) {
    cJSON *map = map_json == NULL ? NULL : cJSON_Parse(map_json);
    handed_map read = {cJSON_CreateObject(), {NULL, NULL, NULL, NULL}, cJSON_CreateArray()};
    CHECK((map_json == NULL || map != NULL) && mapped_models_init(&read.mapped));
    CHECK(hand_models(map, read.variables, &read.mapped, read.lines));
    CHECK(name_mapped_as_listed(&read.mapped, sizes));
    cJSON_Delete(map);
    return read;
}

static handed_map read_map(const char *map_json) {
    model_sizes untold = {NULL, NULL, NULL};
    return read_map_as_listed(map_json, &untold);
}

static void release_map(handed_map *read) {
    cJSON_Delete(read->variables);
    cJSON_Delete(read->lines);
    mapped_models_end(&read->mapped);
}

static void expect_json(const cJSON *actual, const char *expected_json, const char *label) {
    cJSON *expected = cJSON_Parse(expected_json);
    if (expected == NULL || !cJSON_Compare(actual, expected, 1)) {
        char *printed = cJSON_PrintUnformatted(actual);
        fprintf(stderr, "%s: expected %s, got %s\n", label, expected_json, printed);
        cJSON_free(printed);
        check_failures++;
    }
    cJSON_Delete(expected);
}

static void expect_lines(const cJSON *lines, const char *const *parts, size_t count, const char *label) {
    CHECK(cJSON_GetArraySize(lines) == (int)count);
    for (size_t index = 0; index < count; index++) {
        const char *line = cJSON_GetStringValue(cJSON_GetArrayItem(lines, (int)index));
        if (line == NULL || strstr(line, "the model map in " FRONT_DOOR_MODEL_MAP) != line || strstr(line, parts[index]) == NULL) {
            fprintf(stderr, "%s: expected a line holding \"%s\", got \"%s\"\n", label, parts[index], line == NULL ? "(null)" : line);
            check_failures++;
        }
    }
}

static void expect_handed(const char *label, const char *map, const char *expected,
                          const char *const *lines, size_t count) {
    handed_map read = read_map(map);
    expect_json(read.variables, expected, label);
    expect_lines(read.lines, lines, count, label);
    release_map(&read);
}

static void a_launch_hands_the_models_the_map_assigns(void) {
    expect_handed("models under their names",
                  "{\"opus\": " OPUS_ENTRY ", \"sonnet\": [], \"haiku\": [{\"provider\": \"p\", \"model\": \"m-haiku\"}, "
                  "{\"provider\": \"q\", \"model\": \"m-later\"}], \"default\": " OPUS_ENTRY "}",
                  "{\"ANTHROPIC_DEFAULT_OPUS_MODEL\": \"opus\", \"ANTHROPIC_DEFAULT_OPUS_MODEL_NAME\": \"M Opus\", "
                  "\"ANTHROPIC_DEFAULT_HAIKU_MODEL\": \"haiku\", \"ANTHROPIC_DEFAULT_HAIKU_MODEL_NAME\": \"m-haiku\", "
                  "\"ANTHROPIC_MODEL\": \"default\"}",
                  NULL, 0);
    expect_handed("no map", NULL, "{}", NULL, 0);
}

/** A request can reach any entry of a chain, so a fallback's model counts as mapped like the first one's. */
static void every_model_that_can_be_sent_counts_once(void) {
    handed_map read = read_map("{\"opus\": " OPUS_ENTRY ", \"sonnet\": [], \"haiku\": [{\"provider\": \"p\", \"model\": \"m-haiku\"}, "
                               "{\"provider\": \"q\", \"model\": \"m-later\"}], \"fable\": [{\"provider\": \"p\", \"model\": \"m \"}], "
                               "\"default\": " OPUS_ENTRY "}");
    expect_json(read.mapped.ids, "[\"m-opus\", \"m-haiku\", \"m-later\"]", "every mapped model");
    release_map(&read);
}

/** Claude Code must then ask for its own, and a request can still reach the models beside it. */
static void a_slot_holding_the_own_login_hands_no_model(void) {
    handed_map read = read_map("{\"opus\": [{\"ownLogin\": true}, {\"provider\": \"p\", \"model\": \"m-opus\"}], "
                               "\"sonnet\": [{\"provider\": \"q\", \"model\": \"m-sonnet\"}, {\"ownLogin\": true}], "
                               "\"haiku\": [{\"provider\": \"p\", \"model\": \"m-haiku\"}], \"default\": [{\"ownLogin\": true}]}");
    expect_json(read.variables, "{\"ANTHROPIC_DEFAULT_HAIKU_MODEL\": \"haiku\", \"ANTHROPIC_DEFAULT_HAIKU_MODEL_NAME\": \"m-haiku\"}",
                "only the slot without it hands a model");
    expect_json(read.mapped.ids, "[\"m-opus\", \"m-sonnet\", \"m-haiku\"]", "the models of providers");
    expect_json(read.mapped.own_login, "{\"opus\": [\"m-opus\"], \"sonnet\": [\"m-sonnet\"], \"default\": []}",
                "the slots holding it, with the models beside it");
    CHECK(cJSON_GetArraySize(read.lines) == 0);
    release_map(&read);
}

static void expect_fallback(const char *map, const char *expected, const char *expected_slot) {
    handed_map read = read_map(map);
    const char *model = fallback_model(&read.mapped);
    const char *slot = fallback_slot(&read.mapped);
    check_text(model == NULL ? "none" : model, expected, map);
    check_text(slot == NULL ? "none" : slot, expected_slot, map);
    release_map(&read);
}

static void what_nobody_mapped_is_meant_for_the_default_else_for_the_first_mapped_tier(void) {
    expect_fallback("{\"haiku\": [{\"provider\": \"p\", \"model\": \"h\"}], \"opus\": " OPUS_ENTRY
                    ", \"default\": [{\"provider\": \"p\", \"model\": \"d\"}, {\"provider\": \"q\", \"model\": \"e\"}]}", "d", "default");
    expect_fallback("{\"haiku\": [{\"provider\": \"p\", \"model\": \"h\"}], \"mythos\": " OPUS_ENTRY
                    ", \"opus\": [], \"sonnet\": [{\"provider\": \"p\", \"model\": \"s\"}]}", "s", "sonnet");
    expect_fallback("{\"mythos\": " OPUS_ENTRY "}", "m-opus", "none");
    expect_fallback("{\"DEFAULT\": " OPUS_ENTRY ", \"haiku\": [{\"provider\": \"p\", \"model\": \"h\"}]}", "m-opus", "default");
    expect_fallback("{\"Haiku\": " OPUS_ENTRY "}", "m-opus", "haiku");
    expect_fallback("{\"opus\": [{\"ownLogin\": true}, {\"provider\": \"p\", \"model\": \"o\"}]}", "o", "none");
    expect_fallback("{}", "none", "none");
}

/** The front door serves a slot of any name, so what is in it can answer a prompt although no tier shows it. */
static void a_slot_no_tier_is_named_by_counts_and_hands_nothing(void) {
    const char *line[1] = {"tier mythos is none Claude Code has, and the front door still uses it"};
    handed_map read = read_map("{\"mythos\": [{\"provider\": \"p\", \"model\": \"m-big\"}, {\"ownLogin\": true}], \"unused\": []}");
    expect_json(read.variables, "{}", "no variable for a slot that is no tier");
    expect_json(read.mapped.ids, "[\"m-big\"]", "its model counts");
    expect_json(read.mapped.own_login, "{\"mythos\": [\"m-big\"]}", "its own login counts");
    expect_lines(read.lines, line, 1, "a slot that is no tier");
    release_map(&read);
}

static void the_default_slot_is_known_in_any_case(void) {
    const char *repeated[1] = {"tier default is there twice in two cases"};
    expect_handed("Default", "{\"Default\": " OPUS_ENTRY "}", "{\"ANTHROPIC_MODEL\": \"default\"}", NULL, 0);
    expect_handed("both", "{\"Default\": " OPUS_ENTRY ", \"default\": " OPUS_ENTRY "}", "{\"ANTHROPIC_MODEL\": \"default\"}",
                  repeated, 1);
}

static void each_fault_of_the_map_is_skipped_with_a_line(void) {
    const char *no_object[1] = {"holds no object of tiers to lists of models"};
    const char *faults[5] = {"tier op=us is none Claude Code has", "tier mythos is none Claude Code has",
                             "tier sonnet holds no list", "tier fable holds no list",
                             "tier haiku holds a model or name with a control character"};
    const char *repeated[1] = {"tier OPUS is there twice in two cases"};
    const char *unsendable_name[1] = {"tier opus holds a model or name with a control character"};
    const char *opus_alone = "{\"ANTHROPIC_DEFAULT_OPUS_MODEL\": \"opus\", \"ANTHROPIC_DEFAULT_OPUS_MODEL_NAME\": \"M Opus\"}";
    expect_handed("no object", "[\"m-opus\"]", "{}", no_object, 1);
    expect_handed("each fault",
                  "{\"opus\": " OPUS_ENTRY ", \"op=us\": " OPUS_ENTRY ", \"mythos\": " OPUS_ENTRY ", "
                  "\"sonnet\": {\"provider\": \"p\", \"model\": \"m-sonnet\"}, "
                  "\"fable\": [{\"provider\": \"p\", \"model\": \"m-fable\"}, {\"provider\": \"p\"}], "
                  "\"haiku\": [{\"provider\": \"p\", \"model\": \"m\\r\\nX-Injected: 1\"}]}",
                  opus_alone, faults, 5);
    expect_handed("unseen characters",
                  "{\"opus\": " OPUS_ENTRY ", \"haiku\": [{\"provider\": \"p\", \"model\": \"m\\u009b2J\"}]}", opus_alone,
                  faults + 4, 1);
    expect_handed("a tier twice", "{\"opus\": " OPUS_ENTRY ", \"OPUS\": [{\"provider\": \"q\", \"model\": \"other\"}]}",
                  opus_alone, repeated, 1);
    expect_handed("a name with a space at its end",
                  "{\"opus\": [{\"provider\": \"p\", \"model\": \"m-opus\", \"name\": \"M Opus \"}]}", "{}", unsendable_name, 1);
}

#define SMALL "{\"window\": 64000, \"output\": 8000}"
#define LARGE "{\"window\": 500000, \"output\": 8000}"
#define ONE_LISTED "{\"data\": [{\"id\": \"twin\", \"max_input_tokens\": 500000}]}"

/** What a map holding alpha's `twin`, beta's `twin` and alpha's `alone` counts, beside what is listed and known. */
static void expect_named(const char *listing_json, const char *known_json, const char *ids, const char *primaries,
                         const char *beside, const char *label) {
    cJSON *listing = cJSON_Parse(listing_json);
    cJSON *known = cJSON_Parse(known_json);
    model_sizes sizes = {listing, known, NULL};
    handed_map read = read_map_as_listed("{\"opus\": [{\"provider\": \"alpha\", \"model\": \"twin\"}], "
                                         "\"sonnet\": [{\"provider\": \"beta\", \"model\": \"twin\"}, {\"provider\": \"alpha\", \"model\": \"alone\"}], "
                                         "\"haiku\": [{\"ownLogin\": true}, {\"provider\": \"beta\", \"model\": \"twin\"}]}", &sizes);
    expect_json(read.mapped.ids, ids, label);
    expect_json(read.mapped.primaries, primaries, label);
    expect_json(read.mapped.own_login, beside, label);
    check_text(json_text(read.variables, "ANTHROPIC_DEFAULT_OPUS_MODEL_NAME"), "twin", label);
    release_map(&read);
    cJSON_Delete(known);
    cJSON_Delete(listing);
}

static void a_mapped_model_counts_by_the_id_it_is_listed_by(void) {
    expect_named("{\"data\": [{\"id\": \"alpha:twin\"}, {\"id\": \"beta:twin\"}, {\"id\": \"alone\"}]}", "{}",
                 "[\"alpha:twin\", \"beta:twin\", \"alone\"]", "{\"opus\": \"alpha:twin\", \"sonnet\": \"beta:twin\"}",
                 "{\"haiku\": [\"beta:twin\"]}", "both offer it");
    expect_named(ONE_LISTED, "{\"alpha:twin\": " SMALL "}", "[\"alpha:twin\", \"twin\", \"alone\"]",
                 "{\"opus\": \"alpha:twin\", \"sonnet\": \"twin\"}", "{\"haiku\": [\"twin\"]}", "one offers it now, the known one is smaller");
    expect_named(ONE_LISTED, "{\"alpha:twin\": {\"window\": 900000, \"output\": 1}, \"beta:twin\": " LARGE "}", "[\"twin\", \"alone\"]",
                 "{\"opus\": \"twin\", \"sonnet\": \"twin\"}", "{\"haiku\": [\"twin\"]}", "one offers it now, the listed one is smaller");
    expect_named("{\"data\": []}", "{\"twin\": " SMALL ", \"beta:twin\": " LARGE "}", "[\"twin\", \"alone\"]",
                 "{\"opus\": \"twin\", \"sonnet\": \"twin\"}", "{\"haiku\": [\"twin\"]}", "both are only known");
    expect_named("{\"data\": []}", "{\"beta:twin\": " SMALL "}", "[\"twin\", \"beta:twin\", \"alone\"]",
                 "{\"opus\": \"twin\", \"sonnet\": \"beta:twin\"}", "{\"haiku\": [\"beta:twin\"]}", "none is listed, one is known");
}

int main(void) {
    a_launch_hands_the_models_the_map_assigns();
    every_model_that_can_be_sent_counts_once();
    a_slot_holding_the_own_login_hands_no_model();
    what_nobody_mapped_is_meant_for_the_default_else_for_the_first_mapped_tier();
    a_slot_no_tier_is_named_by_counts_and_hands_nothing();
    the_default_slot_is_known_in_any_case();
    each_fault_of_the_map_is_skipped_with_a_line();
    a_mapped_model_counts_by_the_id_it_is_listed_by();
    return check_summary("models_test");
}
