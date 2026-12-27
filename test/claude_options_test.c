#include "check.h"
#include "claude.h"
#include "cJSON.h"
#include "spisor/allocation.h"
#include "spisor/file.h"

/**
 * @file
 * The options and words `claude --help` told of when it was recorded, and the words its documentation tells of, stand in the lists of claude.h, each in the one for whether it
 * takes the next word. Those the help leaves out cannot be told here.
 */

#define NAME_LENGTH 128
#define DESCRIPTION_GAP "  "

static int is_one_of(const char *const *options, const char *name) {
    while (*options != NULL && strcmp(*options, name) != 0) {
        options++;
    }
    return *options != NULL;
}

static void add_problem(cJSON *problems, const char *name, const char *problem) {
    char text[2 * NAME_LENGTH];
    snprintf(text, sizeof text, "%s %s", name, problem);
    cJSON_AddItemToArray(problems, cJSON_CreateString(text));
}

static void compare_option(const char *name, int is_valued, cJSON *problems) {
    int is_listed_valued = is_one_of(CLAUDE_VALUED_OPTIONS, name);
    int is_listed_other = is_one_of(CLAUDE_OTHER_OPTIONS, name);
    if (!is_listed_valued && !is_listed_other) {
        add_problem(problems, name, "is not listed");
    } else if (is_valued != is_listed_valued || is_valued == is_listed_other) {
        add_problem(problems, name, is_valued ? "takes the next word" : "leaves the next word");
    }
}

/** Compares the options of one line, as "-n, --name <name>" before its description; how many there are. */
static size_t compare_line(const char *line, cJSON *problems) {
    char options[NAME_LENGTH];
    size_t length = strcspn(line, "\r\n");
    const char *gap = strstr(line, DESCRIPTION_GAP);
    length = gap != NULL && (size_t)(gap - line) < length ? (size_t)(gap - line) : length;
    snprintf(options, sizeof options, "%.*s", (int)length, line);
    int is_valued = strchr(options, '<') != NULL;
    size_t count = 0;
    options[strcspn(options, "<[")] = '\0';
    for (char *name = strtok(options, ", "); name != NULL; name = strtok(NULL, ", ")) {
        compare_option(name, is_valued, problems);
        count++;
    }
    return count;
}

/** Compares every option of help, whose lines begin with one behind two spaces; how many there are. */
static size_t compare_help(const char *help, cJSON *problems) {
    size_t count = 0;
    for (const char *line = help; line != NULL && *line != '\0'; line = strchr(line, '\n')) {
        line += *line == '\n';
        count += strncmp(line, "  -", 3) == 0 ? compare_line(line + 2, problems) : 0;
    }
    return count;
}

static void expect_problems(const char *help, size_t count, const char *expected) {
    cJSON *problems = cJSON_CreateArray();
    CHECK(compare_help(help, problems) == count);
    char *told = cJSON_PrintUnformatted(problems);
    check_text(told, expected, help);
    cJSON_free(told);
    cJSON_Delete(problems);
}

static void a_changed_option_is_told(void) {
    expect_problems("Options:\n  -n, --name <name>   Set a name\n  -d, --debug [filter]  Debug\n  --add-dir <folders...>\n"
                    "      --of-a-description <x>\n  --bare              Minimal: see --of-another <x>\n",
                    6, "[]");
    expect_problems("  --of-tomorrow <x>  New\r\n  --bare  Old\r\n", 2, "[\"--of-tomorrow is not listed\"]");
    expect_problems("  --bare <level>  Now with a level\n", 1, "[\"--bare takes the next word\"]");
    expect_problems("  --model [model]  Now without\n", 1, "[\"--model leaves the next word\"]");
}

static void the_recorded_options_are_the_listed_ones(void) {
    size_t length = 0;
    char *help = (char *)spisor_read_file_reporting(RECORDED_PATH, &length, &(spisor_read_outcome){SPISOR_READ_FAILED});
    cJSON *problems = cJSON_CreateArray();
    CHECK(help != NULL && compare_help(help, problems) > 0);
    const cJSON *problem;
    cJSON_ArrayForEach(problem, problems) {
        fprintf(stderr, "Claude Code's %s in src/claude.c\n", problem->valuestring);
        check_failures++;
    }
    cJSON_Delete(problems);
    spisor_memory_release(help);
}

static int is_listed_word(const char *name) {
    const claude_word *word = CLAUDE_WORDS;
    while (word->name != NULL && strcmp(word->name, name) != 0) {
        word++;
    }
    return word->name != NULL;
}

/** Compares the words at the begin of text, spelled "one|other"; how many there are. */
static size_t compare_words(const char *text, cJSON *problems) {
    static const char LETTERS[] = "abcdefghijklmnopqrstuvwxyz-";
    size_t count = 0;
    size_t length = text[0] == '-' ? 0 : strspn(text, LETTERS);
    for (const char *name = text; length > 0; count++) {
        char word[NAME_LENGTH];
        snprintf(word, sizeof word, "%.*s", (int)length, name);
        if (!is_listed_word(word)) {
            add_problem(problems, word, "is not listed");
        }
        name += length;
        length = *name == '|' ? strspn(name + 1, LETTERS) : 0;
        name++;
    }
    return count;
}

/** Compares the word behind each begin of a line of text; how many there are. */
static size_t compare_lines(const char *text, const char *begin, cJSON *problems) {
    size_t count = 0;
    for (const char *line = text; line != NULL && *line != '\0'; line = strchr(line, '\n')) {
        line += *line == '\n';
        count += strncmp(line, begin, strlen(begin)) == 0 ? compare_words(line + strlen(begin), problems) : 0;
    }
    return count;
}

static void expect_words(const char *text, const char *begin, size_t count, const char *expected) {
    cJSON *problems = cJSON_CreateArray();
    CHECK(compare_lines(text, begin, problems) == count);
    char *told = cJSON_PrintUnformatted(problems);
    check_text(told, expected, text);
    cJSON_free(told);
    cJSON_Delete(problems);
}

static void a_new_word_is_told(void) {
    expect_words("Commands:\n  agents [options]   Manage\n                     them\n  stop|kill <id>  Stop\n", "  ", 3, "[]");
    expect_words("  stop|end <id>  Stop\n  of-tomorrow  New\n", "  ", 3, "[\"end is not listed\",\"of-tomorrow is not listed\"]");
    expect_words("| `claude` | a |\n| `claude -p \"x\"` | b |\n| `claude \"x\"` | c |\n| `claude logs <id>` | d |\n", "| `claude ", 1, "[]");
}

static void expect_recorded_words(const char *path, const char *begin) {
    size_t length = 0;
    char *text = (char *)spisor_read_file_reporting(path, &length, &(spisor_read_outcome){SPISOR_READ_FAILED});
    cJSON *problems = cJSON_CreateArray();
    CHECK(text != NULL && compare_lines(text, begin, problems) > 0);
    const cJSON *problem;
    cJSON_ArrayForEach(problem, problems) {
        fprintf(stderr, "Claude Code's %s in CLAUDE_WORDS of src/claude.c\n", problem->valuestring);
        check_failures++;
    }
    cJSON_Delete(problems);
    spisor_memory_release(text);
}

/** Whether page, lines of the documentation, has a row for the variable called name. */
static int is_documented(const char *page, const char *name) {
    char row[NAME_LENGTH];
    snprintf(row, sizeof row, "| `%s` |", name);
    return page != NULL && strstr(page, row) != NULL;
}

/** Without it nothing holds the placeholder's session to the front door but the settings it is handed. */
static void the_variable_for_programs_that_start_it_is_documented(void) {
    size_t length = 0;
    char *page = (char *)spisor_read_file_reporting(RECORDED_VARIABLES_PATH, &length, &(spisor_read_outcome){SPISOR_READ_FAILED});
    if (!is_documented(page, CLAUDE_HOST_VARIABLE)) {
        fprintf(stderr, "Claude Code's documentation no longer has " CLAUDE_HOST_VARIABLE ", see src/claude.h\n");
        check_failures++;
    }
    CHECK(!is_documented("| `" CLAUDE_HOST_VARIABLE "_ELSE` | x |", CLAUDE_HOST_VARIABLE));
    spisor_memory_release(page);
}

static void no_option_is_listed_twice(void) {
    for (const char *const *option = CLAUDE_VALUED_OPTIONS; *option != NULL; option++) {
        CHECK(!is_one_of(CLAUDE_OTHER_OPTIONS, *option));
    }
}

int main(void) {
    a_changed_option_is_told();
    the_recorded_options_are_the_listed_ones();
    a_new_word_is_told();
    expect_recorded_words(RECORDED_WORDS_PATH, "  ");
    expect_recorded_words(RECORDED_DOCUMENTED_WORDS_PATH, "| `claude ");
    the_variable_for_programs_that_start_it_is_documented();
    no_option_is_listed_twice();
    return check_summary("claude_options_test");
}
