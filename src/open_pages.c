#include "open_pages.h"

#include <string.h>

#include "claude.h"
#include "cli/refusal.h"
#include "cli/terminal_question.h"
#include "current_folder.h"
#include "find_claude.h"
#include "layers.h"
#include "loader_id.h"
#include "managed_here.h"
#include "nothing_started.h"
#include "pages/claude_pages.h"
#include "program/environment.h"
#include "service_refusal.h"
#include "spisor/allocation.h"
#include "spisor/definition.h"
#include "spisor/path.h"
#include "system.h"

#define DRAWING_REVISION 1
#define SIGNAL_CODE 128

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
    claude_pages *pages;
    pages_ending *ending;
} pages_run;

static int is_drawable(const cJSON *environment) {
    const char *kind = spisor_program_variable(environment, "TERM");
    return cli_terminal_attached() && (kind == NULL || strcmp(kind, "dumb") != 0);
}

/** @implNote Words that cannot be kept for want of memory leave the pages open, where the user can press the key again. */
static void start_after_pages(void *context, const cJSON *words) {
    pages_run *run = context;
    cJSON_Delete(run->ending->words);
    run->ending->words = cJSON_Duplicate(words, 1);
    if (run->ending->words != NULL) {
        run->drawing->leave(run->drawing->context, run->terminal, 0);
    }
}

/** Says in run why no start can come of anything here; 0 with *refusal set or NULL when that could not be found out. */
static int look_for_start(pages_run *run, cJSON **refusal) {
    static const char *const MISSING = CLAUDE_LABEL " was not found on your PATH" NOTHING_STARTED;
    char *binary = NULL;
    run->folder = current_folder(&run->start_refusal);
    if (run->folder == NULL) {
        return run->start_refusal != NULL;
    }
    if (!claude_find(run->program, &binary, refusal)) {
        return 0;
    }
    run->start_refusal = binary == NULL ? cli_refusal(&MISSING, 1, "install " CLAUDE_LABEL ", or put it on your PATH") : NULL;
    int is_known = binary != NULL || run->start_refusal != NULL;
    spisor_memory_release(binary);
    return is_known;
}

/** Finds the services the pages are made with; 0 with *refusal set. */
static int find_services(pages_run *run, cJSON **refusal) {
    struct {
        const char *id;
        uint32_t revision;
        const void *found;
    } services[] = {{"forebay.flow.0", 1, NULL}, {"config", 1, NULL}, {"ui", 1, NULL}, {"processes", 2, NULL},
                    {"places", 1, NULL}, {"pages.0", 1, NULL}, {"forebay.pages.0", 1, NULL}};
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
    return 1;
}

static int prepare(pages_run *run, cJSON **refusal) {
    const char *segments[] = {spisor_program_state(run->program), "hosts", LOADER_ID};
    *refusal = NULL;
    run->environment = layers_users_environment(spisor_program_environment(run->program));
    run->record = spisor_path_join(IS_WINDOWS, segments, sizeof segments / sizeof *segments);
    if (run->environment == NULL || run->record == NULL || !find_services(run, refusal) || !look_for_start(run, refusal)) {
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
    run->place.context = run;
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
    run->ending->code = ending.reason == TERMINAL_REASON_SIGNAL ? SIGNAL_CODE + (int)ending.signal : (int)ending.code;
    if (status != SPISOR_OK || ending.reason != TERMINAL_REASON_ASKED) {
        cJSON_Delete(run->ending->words);
        run->ending->words = NULL;
    }
    return status == SPISOR_OK;
}

static void end_run(pages_run *run) {
    claude_pages_close(run->pages);
    if (run->terminal != NULL) {
        run->drawing->close(run->drawing->context, run->terminal);
    }
    cJSON_Delete(run->start_refusal);
    cJSON_Delete(run->environment);
    spisor_memory_release(run->folder);
    spisor_memory_release(run->record);
}

pages_outcome claude_show_pages(spisor_program *program, const char *page, pages_ending *ending, cJSON **refusal) {
    pages_run run = {.program = program, .ending = ending};
    *ending = (pages_ending){0, NULL};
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
