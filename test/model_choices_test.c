#include <stdio.h>
#include <string.h>

#include "check.h"
#include "model_choices.h"
#include "model_words.h"
#include "spisor/allocation.h"
#include "spisor/file.h"
#include "spisor/json_value.h"
#include "text.h"

/**
 * @file
 * The choices of a page over the real `forebay.flow` and the real `config`: who answers a tier is what the front door's
 * service says, and a change is written only over what the page showed.
 */

#define HOME SCRATCH_PATH "/model-choices/home"
#define PORTABLE SCRATCH_PATH "/model-choices/portable"
#define SETTINGS PORTABLE "/plugins/claude-code-proxy/config.json"
#define SETTINGS_FOLDER PORTABLE "/plugins/claude-code-proxy"
#define DEFAULTS                                                                                                      \
    "{\"defaults\": {\"routing\": {\"tierSourceProvider\": \"claude-code-provider\", \"tierOrder\": [\"opus\", \"sonnet\", " \
    "\"haiku\", \"fable\"], \"tierFallback\": [\"opus\", \"sonnet\", \"haiku\"], \"tierRegex\": \"^claude-([a-z]+)-\\\\d\", "  \
    "\"nativeModelPattern\": \"^claude-\", \"defaultContext\": 0, \"defaultOutput\": 64000}}}"
#define PROVIDERS                                                                                                     \
    "[{\"name\": \"one\", \"models\": [{\"id\": \"big\", \"name\": \"Big One\"}, {\"id\": \"small\", \"name\": \"Small One\"}]}, " \
    "{\"name\": \"two\", \"models\": [{\"id\": \"other\"}]}]"
#define BIG "{\"provider\": \"one\", \"model\": \"big\"}"
#define SMALL "{\"provider\": \"one\", \"model\": \"small\"}"
#define GONE "{\"provider\": \"one\", \"model\": \"old\", \"name\": \"Old One\"}"
#define LOGIN "{\"ownLogin\": true}"
#define MAP(slots) "{\"routing\": {\"modelMap\": {" slots "}}}"

static spisor_value_tree defaults = SPISOR_INIT(spisor_value_tree);

static runtime_config_plugin front_door(void) {
    static runtime_setting_declaration map = {.key = "routing.modelMap", .type = "structured",
                                              .layer = RUNTIME_SETTINGS_LAYER_PORTABLE, .remembered = 1};
    return (runtime_config_plugin){.size = sizeof(runtime_config_plugin), .home = HOME, .portable = PORTABLE,
                                   .plugin = "claude-code-proxy", .config = &defaults.root, .settings = &map, .setting_count = 1};
}

typedef struct scene {
    runtime_config_plugin plugin;
    cJSON *providers;
    model_place place;
} scene;

static void set_settings(const char *stored) {
    (void)remove(SETTINGS);
    CHECK(spisor_make_directories(SETTINGS_FOLDER) == SPISOR_OK);
    if (stored != NULL) {
        CHECK(spisor_replace_file(SETTINGS, (const uint8_t *)stored, strlen(stored)) == SPISOR_OK);
    }
}

/** A scene whose front door has stored in its settings, NULL for no file. */
static void open_scene(scene *opened, const char *stored, const char *providers, int has_own_login) {
    set_settings(stored);
    (void)remove(PORTABLE "/settings.json");
    opened->plugin = front_door();
    opened->providers = cJSON_Parse(providers);
    opened->place = (model_place){forebay_routing_definition_of(), runtime_config_definition_of(), &opened->plugin,
                                  opened->providers, has_own_login};
}

static cJSON *choices_of(scene *opened) {
    cJSON *refusal = NULL;
    cJSON *choices = model_choices(&opened->place, &refusal);
    check_text(refusal == NULL ? "read" : json_text(refusal, "message"), "read", "choices");
    CHECK(choices != NULL);
    cJSON_Delete(refusal);
    return choices;
}

static const cJSON *slot_of(const cJSON *choices, const char *name) {
    const cJSON *slot;
    cJSON_ArrayForEach(slot, member(choices, "slots")) {
        if (strcmp(json_text(slot, "name"), name) == 0) {
            return slot;
        }
    }
    return NULL;
}

static void expect_said(char *said, const char *expected, const char *label) {
    check_text(said == NULL ? "nothing" : said, expected == NULL ? "nothing" : expected, label);
    spisor_memory_release(said);
}

static void expect_answer(const cJSON *choices, const char *slot, const char *expected) {
    int is_out_of_memory = 0;
    expect_said(model_answer_said(slot_of(choices, slot), &is_out_of_memory), expected, slot);
    CHECK(!is_out_of_memory);
}

static void close_scene(scene *opened, cJSON *choices) {
    cJSON_Delete(choices);
    cJSON_Delete(opened->providers);
}

/** Expects who answers the four tiers, in the order opus, sonnet, haiku, fable. */
static void expect_answers(const char *stored, const char *providers, int has_own_login, const char *const *expected) {
    static const char *const SLOTS[] = {"opus", "sonnet", "haiku", "fable"};
    scene opened;
    open_scene(&opened, stored, providers, has_own_login);
    cJSON *choices = choices_of(&opened);
    CHECK(cJSON_GetArraySize(member(choices, "slots")) == 4);
    for (size_t index = 0; index < 4; index++) {
        expect_answer(choices, SLOTS[index], expected[index]);
    }
    close_scene(&opened, choices);
}

#define EVERY(text) (const char *const[]){text, text, text, text}

static void with_nothing_chosen_the_login_answers(void) {
    expect_answers(NULL, PROVIDERS, 1, EVERY("your Claude login answers"));
    expect_answers(MAP("\"opus\": []"), PROVIDERS, 1, EVERY("your Claude login answers"));
    expect_answers(NULL, "[]", 1, EVERY("your Claude login answers"));
    expect_answers(NULL, PROVIDERS, 0, EVERY("nobody answers"));
    expect_answers(NULL, "[]", 0, EVERY("nobody answers"));
}

static void a_chosen_model_answers_its_tier_and_those_nothing_is_chosen_for(void) {
    expect_answers(MAP("\"sonnet\": [" SMALL "]"), PROVIDERS, 1, EVERY("Small One answers"));
    expect_answers(MAP("\"Opus\": [" BIG "], \"sonnet\": [" LOGIN "]"), PROVIDERS, 1,
                   (const char *const[]){"Big One answers", "your Claude login answers", "Big One answers", "Big One answers"});
    expect_answers(MAP("\"opus\": [" LOGIN "], \"haiku\": [" SMALL "]"), PROVIDERS, 1,
                   (const char *const[]){"your Claude login answers", "your Claude login answers", "Small One answers",
                                         "your Claude login answers"});
    expect_answers(MAP("\"opus\": [" BIG "], \"default\": [{\"provider\": \"two\", \"model\": \"other\"}]"), PROVIDERS, 1,
                   (const char *const[]){"Big One answers", "other answers", "other answers", "other answers"});
}

static void a_model_that_is_gone_is_replaced_by_none_but_the_one_behind_it(void) {
    expect_answers(MAP("\"opus\": [" GONE "]"), PROVIDERS, 1, EVERY("nobody answers"));
    expect_answers(MAP("\"opus\": [" GONE ", " SMALL "]"), PROVIDERS, 1, EVERY("Small One answers"));
    expect_answers(MAP("\"opus\": [" GONE ", " LOGIN "], \"haiku\": [" SMALL "]"), PROVIDERS, 1,
                   (const char *const[]){"your Claude login answers", "nobody answers", "Small One answers", "nobody answers"});
    expect_answers(MAP("\"opus\": [" LOGIN ", " BIG "]"), PROVIDERS, 0, EVERY("Big One answers"));
    expect_answers(MAP("\"opus\": [" BIG "]"), "[]", 1, EVERY("nobody answers"));
    expect_answers(MAP("\"opus\": [" GONE "]"), "[{\"name\": \"one\", \"models\": null}]", 1, EVERY("Old One answers"));
}

static void expect_entry(const cJSON *entry, const char *standing, const char *said) {
    int is_out_of_memory = 0;
    check_text(json_text(entry, "standing"), standing, said);
    expect_said(model_entry_said(entry, &is_out_of_memory), said, standing);
}

static void the_chain_of_a_slot_names_what_is_gone(void) {
    int is_out_of_memory = 0;
    scene opened;
    open_scene(&opened, MAP("\"opus\": [" GONE ", " BIG ", " LOGIN ", {\"provider\": \"silent\", \"model\": \"x\"}], "
                            "\"sonnet\": [" GONE "], \"haiku\": [" SMALL "]"),
               "[{\"name\": \"one\", \"models\": [{\"id\": \"big\", \"name\": \"Big One\"}, {\"id\": \"small\"}]}, "
               "{\"name\": \"silent\", \"models\": null}]", 1);
    cJSON *choices = choices_of(&opened);
    const cJSON *chain = member(slot_of(choices, "opus"), "chain");
    CHECK(cJSON_GetArraySize(chain) == 4);
    expect_entry(cJSON_GetArrayItem(chain, 0), "gone", "Old One (not there any more)");
    expect_entry(cJSON_GetArrayItem(chain, 1), "there", "Big One");
    expect_entry(cJSON_GetArrayItem(chain, 2), "there", "your Claude login");
    expect_entry(cJSON_GetArrayItem(chain, 3), "unknown", "x");
    expect_said(model_gone_said(slot_of(choices, "opus"), &is_out_of_memory),
                "Old One is not there any more, so Big One answers, which you put behind it.", "one behind");
    expect_said(model_gone_said(slot_of(choices, "sonnet"), &is_out_of_memory),
                "Old One is not there any more, so nobody answers. No other model takes its place by itself: choose one, or your "
                "Claude login.", "nobody behind");
    expect_said(model_gone_said(slot_of(choices, "haiku"), &is_out_of_memory), NULL, "all there");
    expect_said(model_gone_said(slot_of(choices, "fable"), &is_out_of_memory), NULL, "nothing chosen");
    close_scene(&opened, choices);
}

static void settings_that_cannot_be_read_are_said_to_be(void) {
    static const char *const BROKEN[] = {MAP("\"opus\": \"big\""), MAP("\"opus\": [{\"provider\": \"one\"}]"),
                                         "{\"routing\": {\"modelMap\": 1}}"};
    for (size_t index = 0; index < sizeof BROKEN / sizeof *BROKEN; index++) {
        scene opened;
        cJSON *refusal = NULL;
        open_scene(&opened, BROKEN[index], PROVIDERS, 1);
        cJSON *choices = model_choices(&opened.place, &refusal);
        CHECK(choices == NULL && refusal != NULL && filled_text(json_text(refusal, "message")) != NULL);
        cJSON_Delete(refusal);
        close_scene(&opened, choices);
    }
    scene opened;
    open_scene(&opened, "{ broken", PROVIDERS, 1);
    cJSON *choices = choices_of(&opened);
    CHECK(filled_text(json_text(choices, "doubt")) != NULL);
    expect_answer(choices, "opus", "nobody answers");
    close_scene(&opened, choices);
}

/** What was chosen is noted when it is written, so its loss is told from never having chosen. */
static void a_choice_that_was_lost_is_said_to_be_and_can_be_made_again(void) {
    scene opened;
    cJSON *refusal = NULL;
    cJSON *entry = cJSON_Parse(BIG);
    cJSON *seen = cJSON_CreateArray();
    model_change change = {"opus", seen, 0, entry, NULL};
    open_scene(&opened, NULL, PROVIDERS, 1);
    cJSON_Delete(change_models(&opened.place, &change, &refusal));
    set_settings(NULL);
    cJSON *choices = choices_of(&opened);
    CHECK(filled_text(json_text(choices, "doubt")) != NULL && cJSON_IsFalse(member(choices, "isAnyChosen")));
    expect_answer(choices, "opus", "nobody answers");
    change.doubt = json_text(choices, "doubt");
    cJSON *changed = change_models(&opened.place, &change, &refusal);
    CHECK(refusal == NULL && cJSON_IsNull(member(member(changed, "choices"), "doubt")));
    expect_answer(member(changed, "choices"), "opus", "Big One answers");
    cJSON_Delete(changed);
    cJSON_Delete(seen);
    cJSON_Delete(entry);
    close_scene(&opened, choices);
}

/** What else was lost stands on the page still, so whoever changes one slot there means to keep it. */
static void a_change_on_a_page_from_before_a_loss_writes_nothing(void) {
    scene opened;
    cJSON *refusal = NULL;
    cJSON *entry = cJSON_Parse(BIG);
    cJSON *none = cJSON_CreateArray();
    model_change first = {"sonnet", none, 0, entry, NULL};
    model_change change = {"opus", none, 0, entry, NULL};
    open_scene(&opened, NULL, PROVIDERS, 1);
    cJSON_Delete(change_models(&opened.place, &first, &refusal));
    set_settings(NULL);
    cJSON *changed = change_models(&opened.place, &change, &refusal);
    CHECK(refusal == NULL && cJSON_IsFalse(member(changed, "isChanged")));
    CHECK(filled_text(json_text(member(changed, "choices"), "doubt")) != NULL);
    change.doubt = "another doubt";
    cJSON *again = change_models(&opened.place, &change, &refusal);
    CHECK(refusal == NULL && cJSON_IsFalse(member(again, "isChanged")));
    cJSON_Delete(again);
    cJSON_Delete(changed);
    cJSON_Delete(none);
    close_scene(&opened, entry);
}

static void one_that_is_gone_behind_the_one_that_answers_is_told_too(void) {
    scene opened;
    int is_out_of_memory = 0;
    open_scene(&opened, MAP("\"opus\": [" BIG ", " GONE "]"), PROVIDERS, 1);
    cJSON *choices = choices_of(&opened);
    expect_said(model_gone_said(slot_of(choices, "opus"), &is_out_of_memory),
                "Old One is not there any more. It stands behind Big One, which answers.", "gone behind");
    close_scene(&opened, choices);
}

static void expect_stored(const char *expected, const char *label) {
    size_t length = 0;
    spisor_read_outcome outcome = SPISOR_READ_FAILED;
    char *bytes = (char *)spisor_read_file_reporting(SETTINGS, &length, &outcome);
    cJSON *stored = cJSON_ParseWithLength(bytes == NULL ? "" : bytes, length);
    cJSON *wanted = cJSON_Parse(expected);
    char *printed = cJSON_PrintUnformatted(member(member(stored, "routing"), "modelMap"));
    char *printed_wanted = cJSON_PrintUnformatted(wanted);
    check_text(printed == NULL ? "none" : printed, printed_wanted, label);
    cJSON_free(printed);
    cJSON_free(printed_wanted);
    cJSON_Delete(wanted);
    cJSON_Delete(stored);
    spisor_memory_release(bytes);
}

/** Makes one change of slot over what is there, entry NULL to take out, and expects the map to be `expected` then. */
static void expect_change(const char *stored, const char *slot, size_t at, const char *entry, const char *expected) {
    scene opened;
    cJSON *refusal = NULL;
    open_scene(&opened, stored, PROVIDERS, 1);
    cJSON *choices = choices_of(&opened);
    cJSON *chosen = entry == NULL ? NULL : cJSON_Parse(entry);
    model_change change = {slot, member(slot_of(choices, slot), "stored"), at, chosen, NULL};
    cJSON *changed = change_models(&opened.place, &change, &refusal);
    CHECK(changed != NULL && refusal == NULL && cJSON_IsTrue(member(changed, "isChanged")));
    CHECK(cJSON_GetArraySize(member(member(changed, "choices"), "slots")) == 4);
    expect_stored(expected, stored == NULL ? "nothing" : stored);
    cJSON_Delete(refusal);
    cJSON_Delete(changed);
    cJSON_Delete(chosen);
    close_scene(&opened, choices);
}

static void a_choice_is_written_where_the_user_put_it(void) {
    cJSON *login = model_own_login();
    char *printed = cJSON_PrintUnformatted(login);
    check_text(printed == NULL ? "none" : printed, "{\"ownLogin\":true}", "the login");
    expect_change(NULL, "opus", 0, BIG, "{\"opus\": [" BIG "]}");
    expect_change(MAP("\"opus\": [" BIG "]"), "opus", 1, SMALL, "{\"opus\": [" BIG ", " SMALL "]}");
    expect_change(MAP("\"opus\": [" BIG "]"), "opus", 0, SMALL, "{\"opus\": [" SMALL "]}");
    expect_change(MAP("\"opus\": [" BIG ", " SMALL "]"), "opus", 0, SMALL, "{\"opus\": [" SMALL "]}");
    expect_change(MAP("\"opus\": [" BIG ", " SMALL "]"), "opus", 2, BIG, "{\"opus\": [" SMALL ", " BIG "]}");
    expect_change(MAP("\"opus\": [" BIG "]"), "sonnet", 0, LOGIN, "{\"opus\": [" BIG "], \"sonnet\": [" LOGIN "]}");
    expect_change(MAP("\"Opus\": [" BIG "], \"other\": [" SMALL "]"), "opus", 1, LOGIN,
                  "{\"Opus\": [" BIG ", " LOGIN "], \"other\": [" SMALL "]}");
    expect_change(MAP("\"opus\": [" GONE ", " BIG "]"), "opus", 0, NULL, "{\"opus\": [" BIG "]}");
    expect_change(MAP("\"opus\": [" BIG "], \"haiku\": [" SMALL "]"), "opus", 0, NULL, "{\"haiku\": [" SMALL "]}");
    cJSON_free(printed);
    cJSON_Delete(login);
}

static void a_change_over_what_the_page_did_not_show_is_not_made(void) {
    scene opened;
    cJSON *refusal = NULL;
    cJSON *entry = cJSON_Parse(SMALL);
    open_scene(&opened, MAP("\"opus\": [" BIG "]"), PROVIDERS, 1);
    cJSON *choices = choices_of(&opened);
    model_change change = {"opus", member(slot_of(choices, "opus"), "stored"), 0, entry, NULL};
    set_settings(MAP("\"opus\": [" LOGIN "], \"haiku\": [" BIG "]"));
    cJSON *changed = change_models(&opened.place, &change, &refusal);
    CHECK(changed != NULL && cJSON_IsFalse(member(changed, "isChanged")));
    expect_answer(member(changed, "choices"), "opus", "your Claude login answers");
    expect_stored("{\"opus\": [" LOGIN "], \"haiku\": [" BIG "]}", "left alone");
    cJSON_Delete(changed);
    set_settings(MAP("\"opus\": [" BIG "], \"haiku\": [" BIG "]"));
    changed = change_models(&opened.place, &change, &refusal);
    CHECK(changed != NULL && cJSON_IsTrue(member(changed, "isChanged")));
    expect_stored("{\"opus\": [" SMALL "], \"haiku\": [" BIG "]}", "another tier's change is kept");
    cJSON_Delete(changed);
    cJSON_Delete(refusal);
    cJSON_Delete(entry);
    close_scene(&opened, choices);
}

static void a_change_is_refused_while_the_settings_cannot_be_read(void) {
    scene opened;
    cJSON *refusal = NULL;
    cJSON *entry = cJSON_Parse(BIG);
    cJSON *seen = cJSON_CreateArray();
    model_change change = {"opus", seen, 0, entry, NULL};
    open_scene(&opened, "{ broken", PROVIDERS, 1);
    cJSON *shown = choices_of(&opened);
    change.doubt = json_text(shown, "doubt");
    cJSON *changed = change_models(&opened.place, &change, &refusal);
    CHECK(changed == NULL && refusal != NULL && filled_text(json_text(refusal, "message")) != NULL);
    cJSON_Delete(refusal);
    cJSON_Delete(entry);
    cJSON_Delete(seen);
    cJSON_Delete(shown);
    close_scene(&opened, changed);
}

/** Expects what a page says before the entry at `at` of slot is replaced by entry, NULL to take it out. */
static void expect_told_before(const char *stored, int has_own_login, const char *slot, size_t at, const char *entry,
                               const char *expected) {
    scene opened;
    cJSON *refusal = NULL;
    int is_out_of_memory = 0;
    open_scene(&opened, stored, PROVIDERS, has_own_login);
    cJSON *choices = choices_of(&opened);
    cJSON *chosen = entry == NULL ? NULL : cJSON_Parse(entry);
    model_change change = {slot, member(slot_of(choices, slot), "stored"), at, chosen, NULL};
    cJSON *after = model_choices_after(&opened.place, &change, &refusal);
    CHECK(after != NULL && refusal == NULL);
    expect_said(model_change_said(choices, after, &is_out_of_memory), expected, stored == NULL ? "nothing" : stored);
    cJSON *now = choices_of(&opened);
    CHECK(cJSON_Compare(choices, now, 1));
    cJSON_Delete(now);
    cJSON_Delete(after);
    cJSON_Delete(chosen);
    close_scene(&opened, choices);
}

static void what_answers_after_a_change_is_told_before_it(void) {
    expect_told_before(MAP("\"opus\": [" BIG "]"), 1, "opus", 0, NULL, "No model is chosen then, so your Claude login answers.");
    expect_told_before(MAP("\"opus\": [" BIG "]"), 0, "opus", 0, NULL,
                       "No model is chosen then, so nobody answers until you choose one or sign in to Claude.");
    expect_told_before(MAP("\"opus\": [" BIG "], \"haiku\": [" SMALL "]"), 1, "opus", 0, NULL,
                       "Opus, Sonnet and Fable: Small One answers then.");
    expect_told_before(MAP("\"opus\": [" BIG "], \"haiku\": [" GONE "]"), 1, "opus", 0, NULL,
                       "Opus, Sonnet and Fable: nobody answers then.");
    expect_told_before(MAP("\"opus\": [" BIG ", " SMALL "]"), 1, "opus", 1, NULL, NULL);
    expect_told_before(MAP("\"opus\": [" BIG "]"), 1, "sonnet", 0, LOGIN, "Sonnet: your Claude login answers then.");
}

static void what_an_open_window_takes_up_is_told(void) {
    CHECK(strstr(MODEL_CHANGE_ON_OPEN_WINDOWS, "next prompt") != NULL);
    CHECK(strstr(MODEL_CHANGE_ON_OPEN_WINDOWS, "new window") != NULL);
}

#define OFFER                                                                                                         \
    "In auto mode Claude Code has Sonnet check what it is about to do, and Big One answers for Sonnet now. You can give "    \
    "Sonnet to your Claude login: parts of the conversation then go to Anthropic. If you do not, Claude Code may ask you "   \
    "each time instead."

static void expect_offer(const char *stored, int has_own_login, const char *expected) {
    scene opened;
    int is_out_of_memory = 0;
    open_scene(&opened, stored, PROVIDERS, has_own_login);
    cJSON *choices = choices_of(&opened);
    expect_said(model_check_offer(choices, has_own_login, &is_out_of_memory), expected, stored == NULL ? "nothing" : stored);
    close_scene(&opened, choices);
}

static void sonnet_on_the_login_is_offered_where_another_model_answers_it_unchosen(void) {
    expect_offer(MAP("\"opus\": [" BIG "]"), 1, OFFER);
    expect_offer(MAP("\"default\": [" BIG "]"), 1, OFFER);
    expect_offer(MAP("\"opus\": [" BIG "]"), 0, NULL);
    expect_offer(MAP("\"opus\": [" BIG "], \"sonnet\": [" BIG "]"), 1, NULL);
    expect_offer(MAP("\"opus\": [" LOGIN "], \"haiku\": [" BIG "]"), 1, NULL);
    expect_offer(MAP("\"opus\": [" GONE "]"), 1, NULL);
    expect_offer(NULL, 1, NULL);
}

int main(void) {
    cJSON *declared = cJSON_Parse(DEFAULTS);
    CHECK(spisor_value_of_json(declared, &defaults) == SPISOR_OK);
    with_nothing_chosen_the_login_answers();
    a_chosen_model_answers_its_tier_and_those_nothing_is_chosen_for();
    a_model_that_is_gone_is_replaced_by_none_but_the_one_behind_it();
    the_chain_of_a_slot_names_what_is_gone();
    settings_that_cannot_be_read_are_said_to_be();
    a_choice_that_was_lost_is_said_to_be_and_can_be_made_again();
    a_change_on_a_page_from_before_a_loss_writes_nothing();
    one_that_is_gone_behind_the_one_that_answers_is_told_too();
    a_choice_is_written_where_the_user_put_it();
    a_change_over_what_the_page_did_not_show_is_not_made();
    a_change_is_refused_while_the_settings_cannot_be_read();
    what_answers_after_a_change_is_told_before_it();
    what_an_open_window_takes_up_is_told();
    sonnet_on_the_login_is_offered_where_another_model_answers_it_unchosen();
    spisor_value_release(&defaults);
    cJSON_Delete(declared);
    return check_summary("model_choices_test");
}
