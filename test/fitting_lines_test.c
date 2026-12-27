#include <string.h>

#include "check.h"
#include "fitting_lines.h"
#include "json_of.h"
#include "text.h"

/** @file What the launch told the user fits in one variable, whatever it was. */

#define LONG_LINE 3000

static cJSON *fitted(const cJSON *lines) {
    char *written = fitting_lines(lines);
    CHECK(written != NULL && strlen(written) <= FITTING_LINES_BYTES);
    cJSON *read = json_of(written, strlen(written));
    cJSON_free(written);
    return read;
}

static cJSON *long_lines(int count, char letter) {
    char line[LONG_LINE + 1];
    cJSON *lines = cJSON_CreateArray();
    memset(line, letter, LONG_LINE);
    line[LONG_LINE] = '\0';
    for (int index = 0; index < count; index++) {
        CHECK(add_text_to(lines, line));
    }
    return lines;
}

static void expect_kept(cJSON *lines, int count, int is_cut) {
    cJSON *read = fitted(lines);
    const cJSON *last = cJSON_GetArrayItem(read, cJSON_GetArraySize(read) - 1);
    CHECK(cJSON_GetArraySize(read) == count + is_cut);
    CHECK(cJSON_Compare(cJSON_GetArrayItem(read, 0), cJSON_GetArrayItem(lines, 0), 1) || count == 0);
    CHECK(!is_cut || strcmp(last->valuestring, FITTING_LINES_MORE) == 0);
    cJSON_Delete(read);
    cJSON_Delete(lines);
}

int main(void) {
    char *none = fitting_lines(NULL);
    check_text(none, "[]", "no line");
    cJSON_free(none);
    expect_kept(long_lines(5, 'a'), 5, 0);
    expect_kept(long_lines(6, 'a'), 5, 1);
    expect_kept(long_lines(40, 'a'), 5, 1);
    expect_kept(long_lines(6, '"'), 2, 1);
    expect_kept(long_lines(1, '\x01'), 0, 1);
    return check_summary("fitting_lines_test");
}
