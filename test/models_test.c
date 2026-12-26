#include <stdio.h>
#include <string.h>

#include "check.h"
#include "environment/models.h"

/**
 * @file
 * The user's model map is handed under the names the application asks for a tier by, and a fault in it never stops a
 * launch: it is skipped with a line that says where.
 */

#define NAMES                                                                                                        \
    "{\"tierModel\": \"ACME_DEFAULT_{{TIER}}_MODEL\", \"tierModelName\": \"ACME_DEFAULT_{{TIER}}_MODEL_NAME\", "     \
    "\"model\": \"ACME_MODEL\"}"
#define OPUS_ENTRY "[{\"provider\": \"p\", \"model\": \"m-opus\", \"name\": \"M Opus\"}]"

/** What a launch read of a map: the variables, what it learned and the lines for the user. */
typedef struct handed_map {
    cJSON *variables;
    mapped_models mapped;
    cJSON *lines;
} handed_map;

static handed_map read_map(const char *map_json, const char *names_json) {
    cJSON *map = map_json == NULL ? NULL : cJSON_Parse(map_json);
    cJSON *names = cJSON_Parse(names_json);
    handed_map read = {cJSON_CreateObject(), {NULL, NULL, NULL}, cJSON_CreateArray()};
    CHECK(names != NULL && (map_json == NULL || map != NULL) && mapped_models_init(&read.mapped));
    CHECK(hand_models(map, names, read.variables, &read.mapped, read.lines));
    cJSON_Delete(names);
    cJSON_Delete(map);
    return read;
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
        if (line == NULL || strstr(line, "the model map in " MODEL_MAP_PLACE) != line || strstr(line, parts[index]) == NULL) {
            fprintf(stderr, "%s: expected a line holding \"%s\", got \"%s\"\n", label, parts[index], line == NULL ? "(null)" : line);
            check_failures++;
        }
    }
}

static void expect_handed(const char *label, const char *map, const char *names, const char *expected,
                          const char *const *lines, size_t count) {
    handed_map read = read_map(map, names);
    expect_json(read.variables, expected, label);
    expect_lines(read.lines, lines, count, label);
    release_map(&read);
}

static void a_launch_hands_the_models_the_map_assigns(void) {
    expect_handed("models under their names",
                  "{\"opus\": " OPUS_ENTRY ", \"sonnet\": [], \"haiku\": [{\"provider\": \"p\", \"model\": \"m-haiku\"}, "
                  "{\"provider\": \"q\", \"model\": \"m-later\"}], \"default\": " OPUS_ENTRY "}",
                  NAMES,
                  "{\"ACME_DEFAULT_OPUS_MODEL\": \"opus\", \"ACME_DEFAULT_OPUS_MODEL_NAME\": \"M Opus\", "
                  "\"ACME_DEFAULT_HAIKU_MODEL\": \"haiku\", \"ACME_DEFAULT_HAIKU_MODEL_NAME\": \"m-haiku\", "
                  "\"ACME_MODEL\": \"default\"}",
                  NULL, 0);
    expect_handed("every placeholder replaced", "{\"opus\": " OPUS_ENTRY "}", "{\"tierModel\": \"ZED_{{TIER}}_OR_{{TIER}}\"}",
                  "{\"ZED_OPUS_OR_OPUS\": \"opus\"}", NULL, 0);
    expect_handed("no map", NULL, NAMES, "{}", NULL, 0);
}

/** A request can reach any entry of a chain, so a fallback's model counts as mapped like the first one's. */
static void every_model_that_can_be_sent_counts_once(void) {
    handed_map read = read_map("{\"opus\": " OPUS_ENTRY ", \"sonnet\": [], \"haiku\": [{\"provider\": \"p\", \"model\": \"m-haiku\"}, "
                               "{\"provider\": \"q\", \"model\": \"m-later\"}], \"fable\": [{\"provider\": \"p\", \"model\": \"m \"}], "
                               "\"default\": " OPUS_ENTRY "}",
                               NAMES);
    expect_json(read.mapped.ids, "[\"m-opus\", \"m-haiku\", \"m-later\"]", "every mapped model");
    release_map(&read);
}

/** The application must then ask for its own, and a request can still reach the models beside it. */
static void a_slot_holding_the_own_login_hands_no_model(void) {
    handed_map read = read_map("{\"opus\": [{\"ownLogin\": true}, {\"provider\": \"p\", \"model\": \"m-opus\"}], "
                               "\"sonnet\": [{\"provider\": \"q\", \"model\": \"m-sonnet\"}, {\"ownLogin\": true}], "
                               "\"haiku\": [{\"provider\": \"p\", \"model\": \"m-haiku\"}], \"default\": [{\"ownLogin\": true}]}",
                               NAMES);
    expect_json(read.variables, "{\"ACME_DEFAULT_HAIKU_MODEL\": \"haiku\", \"ACME_DEFAULT_HAIKU_MODEL_NAME\": \"m-haiku\"}",
                "only the slot without it hands a model");
    expect_json(read.mapped.ids, "[\"m-opus\", \"m-sonnet\", \"m-haiku\"]", "the models of providers");
    expect_json(read.mapped.own_login, "{\"opus\": [\"m-opus\"], \"sonnet\": [\"m-sonnet\"], \"default\": []}",
                "the slots holding it, with the models beside it");
    CHECK(cJSON_GetArraySize(read.lines) == 0);
    release_map(&read);
}

static void expect_fallback(const char *map, const char *expected, const char *expected_slot) {
    handed_map read = read_map(map, NAMES);
    cJSON *tiers = cJSON_Parse("[\"opus\", \"sonnet\", \"haiku\"]");
    const char *model = fallback_model(&read.mapped, tiers);
    const char *slot = fallback_slot(&read.mapped, tiers);
    check_text(model == NULL ? "none" : model, expected, map);
    check_text(slot == NULL ? "none" : slot, expected_slot, map);
    cJSON_Delete(tiers);
    release_map(&read);
}

static void what_nobody_mapped_is_meant_for_the_default_else_for_the_first_mapped_tier(void) {
    expect_fallback("{\"haiku\": [{\"provider\": \"p\", \"model\": \"h\"}], \"opus\": " OPUS_ENTRY
                    ", \"default\": [{\"provider\": \"p\", \"model\": \"d\"}, {\"provider\": \"q\", \"model\": \"e\"}]}", "d", "default");
    expect_fallback("{\"haiku\": [{\"provider\": \"p\", \"model\": \"h\"}], \"mythos\": " OPUS_ENTRY
                    ", \"opus\": [], \"sonnet\": [{\"provider\": \"p\", \"model\": \"s\"}]}", "s", "sonnet");
    expect_fallback("{\"mythos\": " OPUS_ENTRY "}", "m-opus", "mythos");
    expect_fallback("{\"opus\": [{\"ownLogin\": true}, {\"provider\": \"p\", \"model\": \"o\"}]}", "o", "none");
    expect_fallback("{}", "none", "none");
}

static void each_fault_of_the_map_is_skipped_with_a_line(void) {
    const char *no_object[1] = {"holds no object of tiers to lists of models"};
    const char *faults[5] = {"tier op=us is not letters, digits and _ alone", "tier sonnet holds no list",
                             "tier haiku holds no list", "tier fable holds no list",
                             "tier mythos holds a model or name with a control character"};
    const char *repeated[1] = {"tier OPUS names a variable an earlier tier already set"};
    const char *unsendable_name[1] = {"tier opus holds a model or name with a control character"};
    const char *opus_alone = "{\"ACME_DEFAULT_OPUS_MODEL\": \"opus\", \"ACME_DEFAULT_OPUS_MODEL_NAME\": \"M Opus\"}";
    expect_handed("no object", "[\"m-opus\"]", NAMES, "{}", no_object, 1);
    expect_handed("each fault",
                  "{\"opus\": " OPUS_ENTRY ", \"op=us\": " OPUS_ENTRY ", "
                  "\"sonnet\": {\"provider\": \"p\", \"model\": \"m-sonnet\"}, \"haiku\": null, "
                  "\"fable\": [{\"provider\": \"p\", \"model\": \"m-fable\"}, {\"provider\": \"p\"}], "
                  "\"mythos\": [{\"provider\": \"p\", \"model\": \"m\\r\\nX-Injected: 1\"}]}",
                  NAMES, opus_alone, faults, 5);
    expect_handed("unseen characters",
                  "{\"opus\": " OPUS_ENTRY ", \"mythos\": [{\"provider\": \"p\", \"model\": \"m\\u009b2J\"}]}", NAMES, opus_alone,
                  faults + 4, 1);
    expect_handed("a tier twice", "{\"opus\": " OPUS_ENTRY ", \"OPUS\": [{\"provider\": \"q\", \"model\": \"other\"}]}", NAMES,
                  opus_alone, repeated, 1);
    expect_handed("a name with a space at its end",
                  "{\"opus\": [{\"provider\": \"p\", \"model\": \"m-opus\", \"name\": \"M Opus \"}]}", NAMES, "{}", unsendable_name, 1);
}

int main(void) {
    a_launch_hands_the_models_the_map_assigns();
    every_model_that_can_be_sent_counts_once();
    a_slot_holding_the_own_login_hands_no_model();
    what_nobody_mapped_is_meant_for_the_default_else_for_the_first_mapped_tier();
    each_fault_of_the_map_is_skipped_with_a_line();
    return check_summary("models_test");
}
