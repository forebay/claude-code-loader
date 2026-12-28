#include "open_pages.h"

#include "current_folder.h"
#include "find_claude.h"
#include "loader_id.h"
#include "managed_here.h"
#include "pages/claude_pages.h"
#include "program/pages.h"
#include "register.h"
#include "session_file.h"
#include "spisor/allocation.h"
#include "spisor/path.h"
#include "system.h"
#include "users_environment.h"

/** Long enough for most plugins to be fetched, and short enough for somebody who waits for a session. */
#define CHANGE_PATIENCE_MILLISECONDS 60000

/** One time the pages are open: what they are made from. */
typedef struct pages_run {
    spisor_program *program;
    claude_pages_place place;
    claude_session session;
    cJSON *environment;
    cJSON *start_refusal;
    char *folder;
    char *record;
    char *session_files;
    claude_pages *pages;
    pages_ending *ending;
} pages_run;

void pages_ending_free(pages_ending *ending) {
    cJSON_Delete(ending->words);
    spisor_memory_release(ending->folder);
    ending->words = NULL;
    ending->folder = NULL;
}

/** @implNote Words that cannot be kept for want of memory leave the pages open, where the user can press the key again. */
static void start_after_pages(void *context, const cJSON *words, const char *folder) {
    pages_run *run = context;
    pages_ending_free(run->ending);
    run->ending->words = cJSON_Duplicate(words, 1);
    run->ending->folder = folder == NULL ? NULL : spisor_memory_duplicate_text(folder);
    if (run->ending->words != NULL && (folder == NULL || run->ending->folder != NULL)) {
        spisor_program_leave_pages(run->program, 0);
    }
}

/** Finds the folder the user is in, or says in run why no start can come of it; 0 when memory runs out. */
static int find_folder(pages_run *run) {
    run->folder = current_folder(&run->start_refusal);
    return run->folder != NULL || run->start_refusal != NULL;
}

static int look_for_claude(void *context, char **binary, cJSON **refusal) {
    const pages_run *run = context;
    return claude_find(run->program, binary, refusal);
}

static int register_loader(void *context, cJSON **refusal) {
    const pages_run *run = context;
    return claude_finish_registration(run->program, refusal);
}

/** Finds the services the pages are made with; 0 with *refusal set. */
static int find_services(pages_run *run, cJSON **refusal) {
    struct {
        const char *id;
        uint32_t revision;
        const void *found;
    } services[] = {{"forebay.flow.0", 1, NULL}, {"config", 1, NULL}, {"ui", 1, NULL}, {"processes", 2, NULL},
                    {"places", 1, NULL}, {"pages.0", 1, NULL}, {"forebay.pages.0", 1, NULL}, {"paths", 1, NULL}};
    for (size_t index = 0; index < sizeof services / sizeof *services; index++) {
        services[index].found = spisor_program_service(run->program, services[index].id, services[index].revision, refusal);
        if (services[index].found == NULL) {
            return 0;
        }
    }
    run->place.flow = services[0].found;
    run->place.config = services[1].found;
    run->place.ui = services[2].found;
    run->place.processes = services[3].found;
    run->place.places = services[4].found;
    run->place.plugin_pages = services[5].found;
    run->place.provider_pages = services[6].found;
    run->place.paths = services[7].found;
    return 1;
}

static const terminal_program *prepare(void *context, cJSON **refusal) {
    pages_run *run = context;
    const char *segments[] = {spisor_program_state(run->program), "hosts", LOADER_ID};
    *refusal = NULL;
    run->environment = users_environment(spisor_program_environment(run->program));
    run->record = spisor_path_join(IS_WINDOWS, segments, sizeof segments / sizeof *segments);
    run->session_files = session_files_folder(spisor_program_state(run->program));
    if (run->environment == NULL || run->record == NULL || run->session_files == NULL ||
        !find_services(run, refusal) || !find_folder(run)) {
        return NULL;
    }
    run->session = (claude_session){.environment = run->environment,
                                    .folder = run->folder,
                                    .managed = managed_place_here(),
                                    .loader_id = LOADER_ID,
                                    .cache = spisor_program_cache(run->program),
                                    .is_on_mac = IS_MAC};
    run->place.session = &run->session;
    run->place.start_refusal = run->start_refusal;
    run->place.record = run->record;
    run->place.session_files = run->session_files;
    run->place.context = run;
    run->place.find = look_for_claude;
    run->place.registers = register_loader;
    run->place.start = start_after_pages;
    run->pages = claude_pages_make(&run->place);
    return run->pages == NULL ? NULL : claude_pages_program(run->pages);
}

static int open_in(void *context, const terminal_writer *writer, cJSON **refusal) {
    const pages_run *run = context;
    return claude_pages_open(run->pages, writer, refusal);
}

static void end_run(void *context, int is_signalled) {
    pages_run *run = context;
    claude_pages_close(run->pages, is_signalled ? 0 : CHANGE_PATIENCE_MILLISECONDS);
    cJSON_Delete(run->start_refusal);
    cJSON_Delete(run->environment);
    spisor_memory_release(run->folder);
    spisor_memory_release(run->record);
    spisor_memory_release(run->session_files);
}

spisor_program_pages_outcome claude_show_pages(spisor_program *program, const char *page, pages_ending *ending, cJSON **refusal) {
    pages_run run = {.program = program, .ending = ending};
    const spisor_program_shown_pages shown = {LOADER_COMMAND, page, &run, prepare, open_in, end_run};
    spisor_program_pages_ending ended;
    *ending = (pages_ending){0, NULL, NULL};
    spisor_program_pages_outcome outcome = spisor_program_show_pages(program, &shown, &ended, refusal);
    ending->code = ended.code;
    if (!ended.is_asked) {
        pages_ending_free(ending);
    }
    return outcome;
}
