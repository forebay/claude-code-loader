#ifndef RUNTIME_SERVICE_H
#define RUNTIME_SERVICE_H

#include <stdio.h>
#include <string.h>

#include <weivel/c/host.h>
#include <weivel/c/host/library.h>
#include <weivel/c/standard.h>
#include <weivel/library.h>

#include "check.h"
#include "spisor/allocation.h"
#include "spisor/file.h"

/** @file The services of the built runtime by their ids, as a program gets them, with no name of a function of its. */

static inline int read_runtime_declaration(weivel_standard_library *declaration) {
    size_t length = 0;
    spisor_read_outcome outcome = SPISOR_READ_FAILED;
    uint8_t *text = spisor_read_file_reporting(RUNTIME_DECLARATION_PATH, &length, &outcome);
    int is_read = text != NULL &&
                  weivel_standard_read_library((const char *)text, length, declaration, NULL) == WEIVEL_STATUS_OK;
    spisor_memory_release(text);
    return is_read;
}

/** The runtime loaded until this process ends, NULL when it could not be. */
static inline weivel_c_library *load_runtime(void) {
    static weivel_standard_library declaration = WEIVEL_INIT(weivel_standard_library);
    weivel_c_host_options options = WEIVEL_INIT(weivel_c_host_options);
    weivel_c_core_load_failure core_failure = WEIVEL_INIT(weivel_c_core_load_failure);
    weivel_c_library_load_failure failure = WEIVEL_INIT(weivel_c_library_load_failure);
    weivel_c_host *host = NULL;
    weivel_c_library *library = NULL;
    options.core_path = WEIVEL_CORE_PATH;
    options.contracts_reader = weivel_c_standard_contracts_reader();
    int is_loaded = read_runtime_declaration(&declaration) &&
                    weivel_c_host_create(&options, &host, &core_failure) == WEIVEL_C_STATUS_OK &&
                    weivel_c_host_load_library(host, RUNTIME_PATH, &declaration, &library, &failure, NULL) == WEIVEL_C_STATUS_OK;
    return is_loaded ? library : NULL;
}

/** The table of the service id, NULL for none. */
static inline const void *runtime_service(const char *id) {
    static weivel_c_library *library;
    const void *table = NULL;
    if (library == NULL) {
        library = load_runtime();
    }
    if (library == NULL || weivel_c_library_definition(library, id, &table) != WEIVEL_C_STATUS_OK) {
        fprintf(stderr, "the runtime answers no %s\n", id);
        table = NULL;
    }
    CHECK(table != NULL);
    return table;
}

#endif
