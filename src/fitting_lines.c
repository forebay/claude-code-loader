#include "fitting_lines.h"

#include <string.h>

#include "text.h"

/** What is left of the bytes once the brackets and the text that says there is more are in. */
#define BYTES_FOR_LINES (FITTING_LINES_BYTES - sizeof "[]" - sizeof "\"" FITTING_LINES_MORE "\",")

/** How many bytes line takes in the array; 0 when memory runs out. */
static size_t written_bytes(const cJSON *line) {
    char *written = cJSON_PrintUnformatted(line);
    size_t bytes = written == NULL ? 0 : strlen(written) + 1;
    cJSON_free(written);
    return bytes;
}

static int add_fitting(cJSON *fitting, const cJSON *lines) {
    size_t left = BYTES_FOR_LINES;
    const cJSON *line;
    cJSON_ArrayForEach(line, lines) {
        size_t bytes = written_bytes(line);
        if (bytes > left) {
            return add_text_to(fitting, FITTING_LINES_MORE);
        }
        if (bytes == 0 || !add_text_to(fitting, line->valuestring)) {
            return 0;
        }
        left -= bytes;
    }
    return 1;
}

char *fitting_lines(const cJSON *lines) {
    cJSON *fitting = cJSON_CreateArray();
    char *written = fitting != NULL && add_fitting(fitting, lines) ? cJSON_PrintUnformatted(fitting) : NULL;
    cJSON_Delete(fitting);
    return written;
}
