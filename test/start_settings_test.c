#include "asking.h"
#include "settings_edit.h"
#include "spisor/allocation.h"
#include "start_settings.h"

/** @file What a session starts with, read and changed in a settings.json that another program writes too. */

#define USERS                                                                                                          \
    "{\n\t\"model\": \"opus\",\n\t\"permissions\": { \"allow\": [\"Read\"], \"defaultMode\": \"plan\" },\n"            \
    "\t\"mine\" : 1.0\n}\n"

static void open_configured(asking_page *page, const char *label, const char *settings) {
    open_page(page, label);
    cJSON_AddStringToObject(page->environment, "CLAUDE_CONFIG_DIR", page->folder);
    if (settings != NULL) {
        write_text(page->folder, "settings.json", settings);
    }
}

static void expect_settings(const cJSON *settings, const char *model, const char *mode, const char *label) {
    CHECK(settings != NULL);
    check_text_or_none(json_text(settings, "model"), model, label);
    check_text_or_none(json_text(settings, "mode"), mode, label);
}

static void expect_read(const asking_page *page, const char *model, const char *mode, const char *label) {
    cJSON *refusal = NULL;
    cJSON *settings = start_settings(page->environment, &refusal);
    CHECK(refusal == NULL);
    expect_settings(settings, model, mode, label);
    cJSON_Delete(settings);
}

static void expect_file(const asking_page *page, const char *expected, const char *label) {
    char *text = read_text(page->folder, "settings.json");
    check_text(text, expected, label);
    spisor_memory_release(text);
}

/** Expects the change to be made or not, and the settings afterwards to be model and mode. */
static void expect_change(const asking_page *page, start_setting setting, const char *seen, const char *wanted,
                          int is_changed, const char *model, const char *mode) {
    cJSON *refusal = NULL;
    cJSON *answer = change_start_setting(page->environment, setting, seen, wanted, &refusal);
    CHECK(refusal == NULL && answer != NULL);
    CHECK(cJSON_IsTrue(member(answer, "isChanged")) == is_changed);
    expect_settings(member(answer, "settings"), model, mode, wanted == NULL ? "unset" : wanted);
    cJSON_Delete(answer);
}

static void what_is_not_set_is_told_as_unset(void) {
    asking_page page;
    open_configured(&page, "unset", NULL);
    expect_read(&page, NULL, NULL, "no file");
    write_text(page.folder, "settings.json", "{\"permissions\":{}}");
    expect_read(&page, NULL, NULL, "neither");
    write_text(page.folder, "settings.json", "{\"model\":null,\"permissions\":{\"defaultMode\":null}}");
    expect_read(&page, NULL, NULL, "both empty");
    write_text(page.folder, "settings.json", "\xEF\xBB\xBF" USERS);
    expect_read(&page, "opus", "plan", "both, behind a mark");
    close_page(&page);
}

static void a_change_leaves_every_other_byte(void) {
    asking_page page;
    open_configured(&page, "change", "\xEF\xBB\xBF" USERS);
    expect_change(&page, START_MODEL, "opus", "sonnet[1m]", 1, "sonnet[1m]", "plan");
    expect_change(&page, START_MODE, "plan", "acceptEdits", 1, "sonnet[1m]", "acceptEdits");
    expect_file(&page,
                "\xEF\xBB\xBF{\n\t\"model\": \"sonnet[1m]\",\n"
                "\t\"permissions\": { \"allow\": [\"Read\"], \"defaultMode\": \"acceptEdits\" },\n\t\"mine\" : 1.0\n}\n",
                "both changed");
    expect_change(&page, START_MODE, "acceptEdits", NULL, 1, "sonnet[1m]", NULL);
    expect_change(&page, START_MODEL, "sonnet[1m]", NULL, 1, NULL, NULL);
    char *text = read_text(page.folder, "settings.json");
    CHECK(text != NULL && strstr(text, "\"allow\": [\"Read\"]") != NULL && strstr(text, "\"mine\" : 1.0") != NULL);
    spisor_memory_release(text);
    close_page(&page);
}

static void a_file_that_is_not_there_is_made(void) {
    asking_page page;
    open_page(&page, "made");
    char *home = below(page.folder, "not-there-yet");
    cJSON_AddStringToObject(page.environment, "CLAUDE_CONFIG_DIR", home);
    expect_change(&page, START_MODE, NULL, NULL, 0, NULL, NULL);
    CHECK(!has_file(home, "settings.json"));
    expect_change(&page, START_MODE, NULL, "plan", 1, NULL, "plan");
    CHECK(has_file(home, "settings.json"));
    spisor_memory_release(home);
    close_page(&page);
}

static void what_was_changed_since_the_page_showed_it_is_not_overwritten(void) {
    asking_page page;
    open_configured(&page, "since", USERS);
    expect_change(&page, START_MODEL, "sonnet", "haiku", 0, "opus", "plan");
    expect_change(&page, START_MODEL, NULL, "haiku", 0, "opus", "plan");
    expect_file(&page, USERS, "as the other wrote it");
    close_page(&page);
}

/** Writes settings, ASCII, in UTF-16 with its mark; what stands in the file is freed by the caller. */
static uint8_t *write_utf16(const asking_page *page, const char *settings, size_t *length) {
    size_t count = strlen(settings);
    char *path = below(page->folder, "settings.json");
    uint8_t *bytes = spisor_memory_allocate_zeroed(count + 1, 2);
    CHECK(path != NULL && bytes != NULL);
    bytes[0] = 0xFF;
    bytes[1] = 0xFE;
    for (size_t index = 0; index < count; index++) {
        bytes[2 * index + 2] = (uint8_t)settings[index];
    }
    *length = 2 * count + 2;
    CHECK(spisor_replace_file(path, bytes, *length) == SPISOR_OK);
    spisor_memory_release(path);
    return bytes;
}

static void expect_bytes(const asking_page *page, const uint8_t *bytes, size_t length) {
    size_t held_length = 0;
    spisor_read_outcome outcome;
    char *path = below(page->folder, "settings.json");
    uint8_t *held = spisor_read_file_reporting(path, &held_length, &outcome);
    CHECK(held != NULL && held_length == length && memcmp(held, bytes, length) == 0);
    spisor_memory_release(held);
    spisor_memory_release(path);
}

static void a_file_in_utf16_is_read_and_says_why_it_is_not_changed(void) {
    asking_page page;
    size_t length = 0;
    cJSON *refusal = NULL;
    open_configured(&page, "utf16", NULL);
    uint8_t *bytes = write_utf16(&page, USERS, &length);
    expect_read(&page, "opus", "plan", "both, in UTF-16");
    expect_change(&page, START_MODEL, "opus", "opus", 0, "opus", "plan");
    CHECK(change_start_setting(page.environment, START_MODEL, "opus", "haiku", &refusal) == NULL);
    const char *message = json_text(refusal, "message");
    CHECK(message != NULL && strstr(message, "settings.json is written in UTF-16") != NULL);
    CHECK(json_text(refusal, "fix") != NULL && strstr(json_text(refusal, "fix"), "UTF-8") != NULL);
    cJSON_Delete(refusal);
    expect_bytes(&page, bytes, length);
    spisor_memory_release(bytes);
    close_page(&page);
}

static void a_file_with_nothing_in_it_sets_nothing(void) {
    asking_page page;
    open_configured(&page, "blank", " \r\n");
    expect_read(&page, NULL, NULL, "nothing but space");
    expect_change(&page, START_MODEL, NULL, "haiku", 1, "haiku", NULL);
    write_text(page.folder, "settings.json", "");
    expect_change(&page, START_MODE, NULL, "plan", 1, NULL, "plan");
    close_page(&page);
}

typedef struct meddler {
    const char *folder;
    int times;
} meddler;

/** Adds what follows the file's first byte, while another program writes the file `times` times. */
static settings_edit_outcome edit_beside(const void *context, const settings_text *now, settings_text *edited,
                                         cJSON **refusal) {
    meddler *other = (meddler *)(size_t)context;
    char text[64];
    const char *parts[3] = {"{\"ours\":1,", now->bytes + 1, ""};
    (void)refusal;
    edited->bytes = spisor_joined_text(parts, 3);
    edited->length = strlen(edited->bytes);
    if (other->times > 0) {
        snprintf(text, sizeof text, "{\"theirs\":%d}", other->times--);
        write_text(other->folder, "settings.json", text);
    }
    return SETTINGS_EDITED;
}

static void a_write_in_between_is_read_again(void) {
    asking_page page;
    cJSON *refusal = NULL;
    open_configured(&page, "between", "{\"theirs\":0}");
    char *path = below(page.folder, "settings.json");
    meddler other = {page.folder, 2};
    CHECK(edit_settings(path, edit_beside, &other, &refusal) == SETTINGS_EDITED);
    expect_file(&page, "{\"ours\":1,\"theirs\":1}", "their last write and ours");
    other.times = 1000;
    CHECK(edit_settings(path, edit_beside, &other, &refusal) == SETTINGS_REFUSED);
    CHECK(refusal != NULL && strstr(json_text(refusal, "message"), "all the time") != NULL);
    cJSON_Delete(refusal);
    spisor_memory_release(path);
    close_page(&page);
}

static void expect_refused(const asking_page *page, const char *settings, start_setting setting, const char *said) {
    cJSON *refusal = NULL;
    write_text(page->folder, "settings.json", settings);
    CHECK(change_start_setting(page->environment, setting, NULL, "plan", &refusal) == NULL);
    const char *message = json_text(refusal, "message");
    CHECK(message != NULL && strstr(message, "settings.json") != NULL && strstr(message, said) != NULL);
    cJSON_Delete(refusal);
    expect_file(page, settings, "left as it is");
}

static void a_file_that_cannot_be_understood_is_named_and_left(void) {
    asking_page page;
    cJSON *refusal = NULL;
    open_configured(&page, "damaged", NULL);
    expect_refused(&page, "{\"model\":", START_MODEL, "holds no JSON object");
    expect_refused(&page, "[]", START_MODEL, "holds no JSON object");
    expect_refused(&page, "{\"permissions\":7}", START_MODE, "holds something else than settings under permissions");
    expect_refused(&page, "{\"model\":{\"id\":\"opus\"}}", START_MODEL, "holds something else than text under model");
    expect_refused(&page, "{\"model\":7}", START_MODE, "holds something else than text under model");
    expect_refused(&page, "{\"permissions\":{\"defaultMode\":[\"plan\"]}}", START_MODE,
                   "holds something else than text under permissions.defaultMode");
    write_text(page.folder, "settings.json", "{\"model\":7}");
    CHECK(start_settings(page.environment, &refusal) == NULL && refusal != NULL);
    cJSON_Delete(refusal);
    refusal = NULL;
    write_text(page.folder, "settings.json", "{");
    CHECK(start_settings(page.environment, &refusal) == NULL && refusal != NULL);
    cJSON_Delete(refusal);
    close_page(&page);
}

int main(void) {
    what_is_not_set_is_told_as_unset();
    a_change_leaves_every_other_byte();
    a_file_that_is_not_there_is_made();
    what_was_changed_since_the_page_showed_it_is_not_overwritten();
    a_write_in_between_is_read_again();
    a_file_in_utf16_is_read_and_says_why_it_is_not_changed();
    a_file_with_nothing_in_it_sets_nothing();
    a_file_that_cannot_be_understood_is_named_and_left();
    return check_summary("start_settings_test");
}
