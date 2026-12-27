#include <string.h>

#include "asking.h"
#include "cli/quiet_run.h"
#include "hook_limit.h"

/** @file A hook that hangs ends by itself, and Claude Code is told nothing of it. */

#define STAY_WORD "stay"
#define MORE_THAN_ENOUGH_MILLISECONDS 10000

static void a_program_that_stays_is_ended_as_if_done(void) {
    cJSON *arguments = cJSON_CreateArray();
    CHECK(add_text_to(arguments, STAY_WORD));
    const cli_quiet_run run = {.executable = SELF_PATH,
                               .arguments = arguments,
                               .timeout_milliseconds = PATIENCE_MILLISECONDS,
                               .most_bytes = 1024};
    cli_quiet_answer said;
    cJSON *refusal = NULL;
    int is_run = cli_run_quietly(&run, &said, &refusal);
    CHECK(is_run && refusal == NULL);
    if (is_run) {
        CHECK(said.exit_code == 0);
        check_text(said.output, "", "what it answers");
        check_text(said.errors, "", "what it says");
        cli_free_quiet_answer(&said);
    }
    cJSON_Delete(refusal);
    cJSON_Delete(arguments);
}

int main(int count, char **arguments) {
    if (count > 1 && strcmp(arguments[1], STAY_WORD) == 0) {
        end_silently_after(200);
        wait_milliseconds(MORE_THAN_ENOUGH_MILLISECONDS);
        return 3;
    }
    a_program_that_stays_is_ended_as_if_done();
    return check_summary("hook_limit_test");
}
