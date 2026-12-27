#include "environment/unheld_start.h"

#include <string.h>

#include "claude.h"
#include "environment/layer_refusal.h"
#include "environment/settings_arguments.h"
#include "front_door.h"
#include "nothing_started.h"

const char *told_elsewhere(const char *const *arguments, size_t count) {
    const claude_elsewhere *option = read_settings_arguments(arguments, count).elsewhere;
    const claude_elsewhere *word = CLAUDE_ELSEWHERE;
    while (count > 0 && word->name != NULL && strcmp(word->name, arguments[0]) != 0) {
        word++;
    }
    if (count > 0 && word->name != NULL) {
        return word->told;
    }
    return option != NULL && settings_place(arguments, count) == CLAUDE_WORD_BEHIND_SETTINGS ? option->told : NULL;
}

int is_left_to_claude(const char *const *arguments, size_t count) {
    return settings_place(arguments, count) == CLAUDE_WORD_WITHOUT_SETTINGS || told_elsewhere(arguments, count) != NULL;
}

static cJSON *background_refusal(const char *option) {
    const char *message[] = {option, " has the session go on when cc has ended, and " FRONT_DOOR_PLUGIN
                                     ", which it would ask for its models, ends with cc" NOTHING_STARTED};
    const char *fix[] = {"leave ", option, " out, or start " CLAUDE_LABEL " with `" CLAUDE_BINARY " ", option, "`"};
    return refusal_with_fix(message, sizeof message / sizeof *message, fix, sizeof fix / sizeof *fix);
}

int is_start_held(const char *const *arguments, size_t count, cJSON **refusal) {
    const char *background = read_settings_arguments(arguments, count).background;
    int is_held = background == NULL || is_left_to_claude(arguments, count);
    *refusal = is_held ? NULL : background_refusal(background);
    return is_held;
}
