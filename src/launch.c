#include "launch.h"

#include <string.h>

#include "background_jobs.h"
#include "claude.h"
#include "cli/child.h"
#include "cli/output.h"
#include "cli/refusal.h"
#include "cli/stops.h"
#include "cli/terminal_question.h"
#include "current_folder.h"
#include "environment/environment.h"
#include "environment/no_front_door.h"
#include "environment/session_settings.h"
#include "environment/settings_arguments.h"
#include "environment/unheld_start.h"
#include "find_claude.h"
#include "fitting_lines.h"
#include "launch_providers.h"
#include "launch_settings.h"
#include "layers.h"
#include "loader_id.h"
#include "managed_here.h"
#include "nothing_started.h"
#include "program/environment.h"
#include "register.h"
#include "run_claude.h"
#include "session_file.h"
#include "settings_sources.h"
#include "spisor/allocation.h"
#include "spisor/mutex.h"
#include "spisor/path.h"
#include "system.h"
#include "text.h"
#include "told_lines.h"
#include "users_environment.h"
#include "woken_session.h"

/** Whoever hears what the launch says: the terminal, and in `told` the hook Claude Code asks once it has drawn over that. */
typedef struct launch_voice {
    spisor_program *program;
    cJSON *told;
    spisor_mutex telling;
} launch_voice;

/** One launch: `binary` with the count `arguments`, for the user of the environment `users`. */
typedef struct claude_start {
    const char *binary;
    const char *const *arguments;
    size_t count;
    const cJSON *users;
    launch_voice voice;
    session_layers *layers;
    launch_settings settings;
    launch_providers providers;
    char *folder;
} claude_start;

/** @implNote A line that is not kept for want of memory was still said here. */
static void say(void *context, const char *text) {
    launch_voice *voice = context;
    spisor_program_say(voice->program, text);
    spisor_mutex_lock(&voice->telling);
    (void)add_text_to(voice->told, text);
    spisor_mutex_unlock(&voice->telling);
}

static int is_stop_asked(void *context, layers_moment moment) {
    (void)context, (void)moment;
    return cli_stop_code() != 0;
}

static void hold_layers(double pid, void *context) {
    const claude_start *start = context;
    layers_hold_for(start->layers, pid);
}

static claude_session session_of(const claude_start *start) {
    const layers_front_door *door = layers_door(start->layers);
    return (claude_session){.environment = start->users,
                            .folder = start->folder,
                            .arguments = start->arguments,
                            .argument_count = start->count,
                            .managed = managed_place_here(),
                            .loader_id = LOADER_ID,
                            .door = {door->asked_address, door->authorization},
                            .is_door_missing = door->is_missing,
                            .why_door_is_missing = door->why_missing,
                            .address = door->address,
                            .upstream = start->settings.upstream,
                            .map = start->settings.map,
                            .settings = start->settings.own,
                            .providers = start->providers.now,
                            .cache = spisor_program_cache(start->voice.program),
                            .is_on_mac = IS_MAC};
}

/** Learns what the session is made of beside its front door; 0 with *refusal set, or with it NULL when memory runs out. */
static int learn_session(claude_start *start, cJSON **refusal) {
    settings_sources sources;
    int is_read = settings_sources_find(start->voice.program, &sources, refusal) &&
                  launch_settings_read(&sources, layers_door(start->layers)->manifest, &start->settings, refusal);
    settings_sources_end(&sources);
    if (!is_read) {
        return 0;
    }
    start->folder = current_folder(refusal);
    return start->folder != NULL && launch_providers_look(start->layers, &start->providers);
}

static void say_lines(launch_voice *voice, const char *first, const cJSON *lines) {
    const cJSON *line;
    if (first != NULL) {
        say(voice, first);
    }
    cJSON_ArrayForEach(line, lines) {
        say(voice, line->valuestring);
    }
}

/** Hands Claude Code's environment what this program's hook tells; 0 when memory runs out. */
static int add_told_lines(launch_voice *voice, cJSON *environment) {
    spisor_mutex_lock(&voice->telling);
    char *lines = fitting_lines(voice->told);
    spisor_mutex_unlock(&voice->telling);
    int is_added = lines != NULL && spisor_program_set_variable(environment, TOLD_LINES_VARIABLE, lines);
    cJSON_free(lines);
    return is_added;
}

/** Says refusal, which is freed, and answers its code; that of a stop where one was asked for, which explains itself. */
static int refuse_unless_stopped(cJSON *refusal) {
    int code = cli_stop_code();
    if (code == 0) {
        return cli_refuse_printably(refusal);
    }
    cJSON_Delete(refusal);
    return code;
}

/**
 * Runs Claude Code, which has the terminal's stops to itself meanwhile: 1 with the code it ended with in *code; 0 with that
 * of a refusal, or of a stop asked for right before.
 */
static int run_unstopped(claude_start *start, const cJSON *arguments, const cJSON *environment, int *code) {
    cJSON *refusal = NULL;
    const cli_child_watch watch = {hold_layers, NULL, 0, start};
    cli_give_stops_back();
    *code = cli_stop_code();
    int is_stopped = *code != 0;
    int has_run = !is_stopped && run_claude(start->binary, arguments, environment, &watch, code, &refusal);
    cli_take_stops();
    if (!has_run && !is_stopped) {
        *code = cli_refuse_printably(refusal);
    }
    return has_run;
}

/** Says once more what Claude Code drew over. */
static void say_again(const claude_start *start) {
    if (cli_error_is_terminal() && cli_terminal_attached()) {
        spisor_program_say_again(start->voice.program);
    }
}

static void learn_sizes(claude_start *start, claude_models *models) {
    launch_providers_end(&start->providers);
    if (launch_providers_look(start->layers, &start->providers)) {
        claude_session session = session_of(start);
        claude_learn_sizes(&session, models);
    }
}

/** The variables of after that before has not or has otherwise, freed; NULL when memory runs out. */
static cJSON *added_variables(const cJSON *before, const cJSON *after) {
    cJSON *added = cJSON_CreateObject();
    const cJSON *variable;
    cJSON_ArrayForEach(variable, after) {
        const char *earlier = spisor_program_variable(before, variable->string);
        int is_added = earlier == NULL || strcmp(earlier, variable->valuestring) != 0;
        if (is_added && cJSON_AddStringToObject(added, variable->string, variable->valuestring) == NULL) {
            cJSON_Delete(added);
            return NULL;
        }
    }
    return added;
}

/**
 * Adds to environment what this program and the layers alone read; it by itself, freed, NULL when memory runs out.
 *
 * @implNote The note comes last and names every variable that differs from the user's, so nothing may be set behind it.
 */
static cJSON *add_ours(claude_start *start, cJSON *environment) {
    cJSON *before = settle_environment(environment) ? cJSON_Duplicate(environment, 1) : NULL;
    int is_added = before != NULL && add_told_lines(&start->voice, environment) && add_note_without_secrets(environment, start->users);
    cJSON *ours = is_added ? added_variables(before, environment) : NULL;
    cJSON_Delete(before);
    return ours;
}

/** The folder of the settings files, freed; NULL when memory runs out. */
static char *sessions_folder(const spisor_program *program) {
    const char *segments[] = {spisor_program_state(program), "entries", LOADER_ID, "sessions"};
    return spisor_path_join(IS_WINDOWS, segments, sizeof segments / sizeof *segments);
}

/** Writes settings to a file of this session's; NULL as session_file_write. */
static session_file *write_settings(const claude_start *start, const cJSON *settings, cJSON **refusal) {
    char *folder = sessions_folder(start->voice.program);
    char *text = settings == NULL ? NULL : cJSON_PrintUnformatted(settings);
    char *jobs = NULL;
    int is_ready = folder != NULL && text != NULL && find_background_jobs(start->users, &jobs);
    session_file *file = is_ready ? session_file_write(folder, jobs, text, refusal) : NULL;
    spisor_memory_release(jobs);
    cJSON_free(text);
    spisor_memory_release(folder);
    return file;
}

/** Ends file, and says so when a session of this one may go on in the background, which asks nobody any more. */
static void end_settings(claude_start *start, session_file *file) {
    if (session_file_end(file)) {
        say(&start->voice, "a session of this window may go on in the background, where it asks nobody once cc has ended: "
                           "`claude agents` lists it, and `claude rm` takes it away");
    }
}

/** Runs Claude Code with settings of this program's own, which it goes by before every file; 0 with *code as run_unstopped. */
static int run_with_settings(claude_start *start, const claude_session *session, const claude_models *models,
                             cJSON *environment, int *code) {
    cJSON *refusal = NULL;
    cJSON *ours = add_ours(start, environment);
    cJSON *settings = ours == NULL ? NULL : session_settings(session, models->given_settings, environment, ours, &refusal);
    session_file *file = settings == NULL ? NULL : write_settings(start, settings, &refusal);
    cJSON *arguments = file == NULL ? NULL : arguments_with_settings(start->arguments, start->count, session_file_path(file));
    int has_run = arguments != NULL && run_unstopped(start, arguments, environment, code);
    if (arguments == NULL) {
        *code = refuse_unless_stopped(refusal);
    }
    end_settings(start, file);
    cJSON_Delete(arguments);
    cJSON_Delete(settings);
    cJSON_Delete(ours);
    return has_run;
}

/** @implNote Asking the front door takes seconds, in which a stop may be asked for; run_unstopped looks for one. */
static int run_with(claude_start *start, const claude_session *session) {
    claude_models models;
    cJSON *refusal = NULL;
    cJSON *environment = claude_environment(session, &models, &refusal);
    say_lines(&start->voice, start->settings.doubt, models.lines);
    int code = environment == NULL ? refuse_unless_stopped(refusal) : 0;
    if (environment != NULL && run_with_settings(start, session, &models, environment, &code)) {
        say_again(start);
        learn_sizes(start, &models);
    }
    claude_models_end(&models);
    cJSON_Delete(environment);
    return code;
}

static int run_in_layers(claude_start *start) {
    cJSON *refusal = NULL;
    claude_session session = session_of(start);
    if (!has_front_door(&session)) {
        return cli_refuse_printably(no_front_door_refusal(&session));
    }
    if (!learn_session(start, &refusal)) {
        return cli_refuse_printably(refusal);
    }
    session = session_of(start);
    return run_with(start, &session);
}

static int run_stoppable(claude_start *start) {
    const layers_voice voice = {&start->voice, say, is_stop_asked};
    cJSON *refusal = NULL;
    cli_outlive_readers();
    cli_take_stops();
    layers_outcome outcome = layers_open(start->voice.program, spisor_program_environment(start->voice.program), &voice,
                                         &start->layers, &refusal);
    int code = outcome == LAYERS_FAILED ? cli_refuse_printably(refusal) : cli_stop_code();
    if (outcome == LAYERS_FORMED && code == 0) {
        code = run_in_layers(start);
    }
    layers_close(start->layers);
    cli_give_stops_back();
    return code;
}

static int start_claude(spisor_program *program, const char *binary, int count, char **arguments) {
    cJSON *users = users_environment(spisor_program_environment(program));
    claude_start start = {.binary = binary,
                          .arguments = (const char *const *)arguments,
                          .count = (size_t)count,
                          .users = users,
                          .voice = {program, cJSON_CreateArray(), SPISOR_MUTEX_INIT}};
    int code = users == NULL || start.voice.told == NULL ? cli_refuse(NULL) : run_stoppable(&start);
    launch_providers_end(&start.providers);
    launch_settings_end(&start.settings);
    spisor_memory_release(start.folder);
    cJSON_Delete(start.voice.told);
    cJSON_Delete(users);
    return code;
}

/** Says what the user has to know of arguments that go past the front door. */
static void say_of_left(spisor_program *program, const cJSON *environment, const char *const *arguments, size_t count) {
    char *sessions = sessions_folder(program);
    const char *elsewhere = told_elsewhere(arguments, count);
    const char *told = elsewhere != NULL || sessions == NULL ? elsewhere : told_of_woken_session(environment, sessions, arguments, count);
    if (told != NULL) {
        spisor_program_say(program, told);
    }
    spisor_memory_release(sessions);
}

/** Runs Claude Code as typed, with what the user has. */
static int leave_to_claude(spisor_program *program, const char *binary, int count, char **arguments) {
    cJSON *environment = users_environment(spisor_program_environment(program));
    cJSON *typed = cJSON_CreateStringArray((const char *const *)arguments, count);
    cJSON *refusal = NULL;
    int code = 0;
    cli_outlive_readers();
    say_of_left(program, environment, (const char *const *)arguments, (size_t)count);
    if (environment == NULL || typed == NULL || !run_claude(binary, typed, environment, NULL, &code, &refusal)) {
        code = cli_refuse_printably(refusal);
    }
    cJSON_Delete(typed);
    cJSON_Delete(environment);
    return code;
}

static int find_installed(spisor_program *program, char **binary, cJSON **refusal) {
    static const char *const MISSING = CLAUDE_LABEL " was not found on your PATH" NOTHING_STARTED;
    if (claude_find(program, binary, refusal) && *binary == NULL) {
        *refusal = cli_refusal(&MISSING, 1, "install " CLAUDE_LABEL ", or put it on your PATH, then start again");
    }
    return *binary != NULL;
}

int claude_launch(spisor_program *program, int count, char **arguments) {
    char *binary = NULL;
    cJSON *refusal = NULL;
    int is_left = is_left_to_claude((const char *const *)arguments, (size_t)count);
    int may_start = is_start_held((const char *const *)arguments, (size_t)count, &refusal) &&
                    find_installed(program, &binary, &refusal) && (is_left || claude_finish_registration(program, &refusal));
    int code = !may_start ? cli_refuse_printably(refusal)
               : is_left  ? leave_to_claude(program, binary, count, arguments)
                          : start_claude(program, binary, count, arguments);
    spisor_memory_release(binary);
    return code;
}
