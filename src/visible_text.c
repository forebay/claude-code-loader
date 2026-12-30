#include "visible_text.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "spisor/allocation.h"
#include "spisor/javascript.h"
#include "text.h"

/** The most bytes one character is written with as its number, `<U+10FFFF>`. */
#define NUMBER_BYTES 10

/** The most bytes the count of a run of spaces is written with, `<18446744073709551615 spaces>`. */
#define COUNT_BYTES 30

typedef struct character_range {
    uint32_t first;
    uint32_t last;
} character_range;

/**
 * @implNote The control and format characters of Unicode, its line and paragraph separators, every space but the usual one,
 * and the letters and signs that show nothing.
 */
static const character_range UNSEEN[] = {
    {0x0000, 0x001F}, {0x007F, 0x00A0}, {0x00AD, 0x00AD}, {0x034F, 0x034F}, {0x061C, 0x061C},   {0x115F, 0x1160},
    {0x1680, 0x1680}, {0x17B4, 0x17B5}, {0x180B, 0x180F}, {0x2000, 0x200F}, {0x2028, 0x202F},   {0x205F, 0x206F},
    {0x2800, 0x2800}, {0x3000, 0x3000}, {0x3164, 0x3164}, {0xFE00, 0xFE0F}, {0xFEFF, 0xFEFF},   {0xFFA0, 0xFFA0},
    {0xFFF0, 0xFFFB}, {0x1D173, 0x1D17A}, {0xE0000, 0xE0FFF},
};

static int is_unseen(uint32_t character) {
    for (size_t index = 0; index < sizeof UNSEEN / sizeof *UNSEEN; index++) {
        if (character >= UNSEEN[index].first && character <= UNSEEN[index].last) {
            return 1;
        }
    }
    return 0;
}

char *visible_text(const char *text) {
    char *visible = spisor_memory_allocate(strlen(text) * NUMBER_BYTES + 1);
    char *end = visible;
    size_t next = 0;
    while (visible != NULL && text[next] != '\0') {
        size_t start = next;
        uint32_t character = spisor_utf8_next(text, &next);
        if (is_unseen(character)) {
            end += snprintf(end, NUMBER_BYTES + 1, "<U+%04X>", (unsigned)character);
        } else {
            memcpy(end, text + start, next - start);
            end += next - start;
        }
    }
    if (visible != NULL) {
        *end = '\0';
    }
    return visible;
}

/** Whether a page would draw the count spaces at `at` in command otherwise than they stand there. */
static int is_run_lost(const char *command, const char *at, size_t count) {
    return count > 1 || (count == 1 && (at == command || at[count] == '\0'));
}

/** command with its lost runs of spaces counted. */
static char *counted_spaces(const char *command) {
    char *counted = spisor_memory_allocate(strlen(command) * COUNT_BYTES + 1);
    char *end = counted;
    while (counted != NULL && *command != '\0') {
        size_t count = strspn(command, " ");
        int is_at_start = end == counted;
        if (is_run_lost(is_at_start ? command : NULL, command, count)) {
            end += snprintf(end, COUNT_BYTES + 1, count == 1 ? "<%zu space>" : "<%zu spaces>", count);
            command += count;
        } else {
            *end++ = *command++;
        }
    }
    if (counted != NULL) {
        *end = '\0';
    }
    return counted;
}

char *visible_command(const char *command) {
    char *visible = visible_text(command);
    char *counted = visible == NULL ? NULL : counted_spaces(visible);
    spisor_memory_release(visible);
    return counted;
}

int add_visible(cJSON *object, const char *name, const char *text) {
    char *visible = text == NULL ? NULL : visible_text(text);
    int is_added = (text == NULL || visible != NULL) && add_optional_text(object, name, visible);
    spisor_memory_release(visible);
    return is_added;
}
