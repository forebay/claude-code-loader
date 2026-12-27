#include "allocation.h"
#include "cJSON.h"
#include "check.h"
#include "hook_events.h"

/** @file The main of the program, built under another name, and which allocator it leaves cJSON with. */

#if defined(_WIN32)
#include <wchar.h>

int loader_main(int count, wchar_t **arguments);
#define WIDE(text) L##text
#define WORD(text) WIDE(text)
typedef wchar_t word;
#else
int loader_main(int count, char **arguments);
#define WORD(text) text
typedef char word;
#endif

/** How many blocks of the library's own allocator one item of cJSON takes. */
static int64_t blocks_of_an_item(void) {
    int64_t before = spisor_memory_live_blocks();
    cJSON *item = cJSON_CreateNull();
    int64_t blocks = spisor_memory_live_blocks() - before;
    cJSON_Delete(item);
    return blocks;
}

int main(void) {
    word program[] = WORD("claude-code-loader");
    word hook[] = WORD(HOOK_WORD);
    word event[] = WORD("of-a-later-version");
    word *arguments[] = {program, hook, event, NULL};
    CHECK(blocks_of_an_item() == 0);
    CHECK(loader_main(3, arguments) == 0);
    CHECK(blocks_of_an_item() == 1);
    return check_summary("main_test");
}
