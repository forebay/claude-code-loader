#include "open_pages.h"

#include <string.h>

#include "cli/terminal_question.h"
#include "current_folder.h"
#include "find_claude.h"
#include "loader_id.h"
#include "managed_here.h"
#include "pages/claude_pages.h"
#include "program/environment.h"
#include "register.h"
#include "service_refusal.h"
#include "session_file.h"
#include "spisor/allocation.h"
#include "spisor/definition.h"
#include "spisor/path.h"
#include "system.h"
#include "users_environment.h"

#define DRAWING_REVISION 1
#define SIGNAL_CODE 128
/** Long enough for most plugins to be fetched, and short enough for somebody who waits for a session. */
#define CHANGE_PATIENCE_MILLISECONDS 60000

/** One time the pages are open: what they are made from, and the terminal they end. */
typedef struct pages_run {
    spisor_program *program;
    const terminal_pages *drawing;
    terminal_opened *terminal;
    claude_pages_place place;
    claude_session session;
    cJSON *environment;
    cJSON *start_refusal;
    char *folder;
    char *record;
    char *session_files;
    claude_pages *pages;
    pages_ending *ending;
    int is_signalled;
} pages_run;

void pages_ending_free(pages_ending *ending) {
    cJSON_Delete(ending->words);
    spisor_memory_release(ending->folder);
    ending->words = NULL;
    ending->folder = NULL;
}

static int is_drawable(const cJSON *environment) {
    const char *kind = spisor_program_variable(environment, "TERM");
    return cli_terminal_attached() && (kind == NULL || strcmp(kind, "dumb") != 0);
}

/** @implNote Words that cannot be kept for want of memory leave the pages open, where the user can press the key again. */
static void start_after_pages(void *context, const cJSON *words, const char *folder) {
    pages_run *run = context;
    pages_ending_free(run->ending);
    run->ending->words = cJSON_Duplicate(words, 1);
    run->ending->folder = folder == NULL ? NULL : spisor_memory_duplicate_text(folder);
    if (run->ending->words != NULL && (folder == NULL || run->ending->folder != NULL)) {
        run->drawing->leave(run->drawing->context, run->terminal, 0);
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

static int prepare(pages_run *run, cJSON **refusal) {
    const char *segments[] = {spisor_program_state(run->program), "hosts", LOADER_ID};
    *refusal = NULL;
    run->environment = users_environment(spisor_program_environment(run->program));
    run->record = spisor_path_join(IS_WINDOWS, segments, sizeof segments / sizeof *segments);
    run->session_files = session_files_folder(spisor_program_state(run->program));
    if (run->environment == NULL || run->record == NULL || run->session_files == NULL ||
        !find_services(run, refusal) || !find_folder(run)) {
        return 0;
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
    return run->pages != NULL;
}

/** Opens the terminal and the pages in it; 0 as prepare. */
static int open_terminal(pages_run *run, const char *page, cJSON **refusal) {
    terminal_options options = SPISOR_INIT(terminal_options);
    spisor_refusal why = SPISOR_INIT(spisor_refusal);
    const terminal_writer *writer = NULL;
    options.name = "cc";
    options.page = page;
    spisor_status status = run->drawing->open(run->drawing->context, &options, claude_pages_program(run->pages),
                                              &run->terminal, &writer, &why);
    *refusal = status == SPISOR_OK ? NULL : service_refusal(status, &why);
    run->drawing->release_refusal(run->drawing->context, &why);
    return status == SPISOR_OK && claude_pages_open(run->pages, writer, refusal);
}

static int run_terminal(pages_run *run, cJSON **refusal) {
    terminal_ending ending = SPISOR_INIT(terminal_ending);
    spisor_refusal why = SPISOR_INIT(spisor_refusal);
    spisor_status status = run->drawing->run(run->drawing->context, run->terminal, &ending, &why);
    *refusal = status == SPISOR_OK ? NULL : service_refusal(status, &why);
    run->drawing->release_refusal(run->drawing->context, &why);
    run->is_signalled = ending.reason == TERMINAL_REASON_SIGNAL;
    run->ending->code = run->is_signalled ? SIGNAL_CODE + (int)ending.signal : (int)ending.code;
    if (status != SPISOR_OK || ending.reason != TERMINAL_REASON_ASKED) {
        pages_ending_free(run->ending);
    }
    return status == SPISOR_OK;
}

static void end_run(pages_run *run) {
    claude_pages_close(run->pages, run->is_signalled ? 0 : CHANGE_PATIENCE_MILLISECONDS);
    if (run->terminal != NULL) {
        run->drawing->close(run->drawing->context, run->terminal);
    }
    cJSON_Delete(run->start_refusal);
    cJSON_Delete(run->environment);
    spisor_memory_release(run->folder);
    spisor_memory_release(run->record);
    spisor_memory_release(run->session_files);
}

pages_outcome claude_show_pages(spisor_program *program, const char *page, pages_ending *ending, cJSON **refusal) {
    pages_run run = {.program = program, .ending = ending};
    *ending = (pages_ending){0, NULL, NULL};
    *refusal = NULL;
    if (!is_drawable(spisor_program_environment(program))) {
        return PAGES_UNSEEN;
    }
    run.drawing = spisor_program_pages(program, "terminal.pages.0", DRAWING_REVISION, refusal);
    if (run.drawing == NULL) {
        return *refusal == NULL ? PAGES_UNSEEN : PAGES_FAILED;
    }
    int is_shown = prepare(&run, refusal) && open_terminal(&run, page, refusal) && run_terminal(&run, refusal);
    end_run(&run);
    return is_shown ? PAGES_SHOWN : PAGES_FAILED;
}
