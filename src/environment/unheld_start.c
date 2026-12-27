#include "environment/unheld_start.h"

#include "claude.h"
#include "environment/layer_refusal.h"
#include "environment/settings_arguments.h"
#include "front_door.h"

static cJSON *background_refusal(const char *option) {
    const char *message[] = {option, " has the session go on when cc has ended, and " FRONT_DOOR_PLUGIN
                                     ", which it would ask for its models, ends with cc, so nothing was started"};
    const char *fix[] = {"leave ", option, " out, or start " CLAUDE_LABEL " with `" CLAUDE_BINARY " ", option, "`"};
    return refusal_with_fix(message, sizeof message / sizeof *message, fix, sizeof fix / sizeof *fix);
}

static cJSON *elsewhere_refusal(const char *word) {
    const char *message[] = {word, " runs sessions that take no settings from cc and so go past " FRONT_DOOR_PLUGIN ", so nothing was started"};
    const char *fix[] = {"start it with `" CLAUDE_BINARY " ", word, "`"};
    return refusal_with_fix(message, sizeof message / sizeof *message, fix, sizeof fix / sizeof *fix);
}

int is_start_held(const char *const *arguments, size_t count, cJSON **refusal) {
    claude_word_kind place = settings_place(arguments, count);
    const char *background = read_settings_arguments(arguments, count).background;
    *refusal = NULL;
    if (place == CLAUDE_WORD_OF_SESSIONS_ELSEWHERE) {
        *refusal = elsewhere_refusal(arguments[0]);
        return 0;
    }
    if (place != CLAUDE_WORD_WITHOUT_SETTINGS && background != NULL) {
        *refusal = background_refusal(background);
        return 0;
    }
    return 1;
}
