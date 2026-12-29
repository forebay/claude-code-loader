#ifndef ENVIRONMENT_WINDOW_H
#define ENVIRONMENT_WINDOW_H

#include "cJSON.h"

/** The mapped model with the smallest window: its id, borrowed, its window and its output limit, 0 for none. */
typedef struct smallest_model {
    const char *id;
    double window;
    double output;
} smallest_model;

/**
 * The sizes of a session's models: the `listing` the front door answered, NULL for none, and `known`, {id: {window,
 * output}} of the models of an earlier start, which counts only for a model the listing does not hold and where both are
 * whole numbers a model can have, since the file it is kept in may be damaged. `chosen` are the models the user chose by
 * their full ids, `<provider>:<model>`, NULL for none.
 */
typedef struct model_sizes {
    const cJSON *listing;
    const cJSON *known;
    const cJSON *chosen;
} model_sizes;

/**
 * What the chosen model of a full id counts by, a part of that id: the full id where it is listed, else the smaller of the
 * size known under that and the one of its own id, else its own id.
 *
 * @implNote The front door lists a model by its full id only where two providers offer it, so its own id may stand for the
 * model of another provider while the chosen one is slow.
 */
const char *counted_id(const model_sizes *sizes, const char *full);

/** The size model `id` is listed with, else, when it is not listed, the one known of it; 0 for each nobody told. */
smallest_model told_size(const model_sizes *sizes, const char *id);

/**
 * Sets *smallest to the model with the smallest context window, in tokens, among the ids of `mapped`, empty only when
 * none is mapped. A model listed with no window, or 0, counts with the assumed one, and so does one neither listed nor
 * known. Each such model, each that counts with a known size, and each chosen one whose size is open (counted_id) adds one
 * line to `warnings`, which says why, unless
 * there is no listing at all, whose caller says so; 0 when memory runs out.
 */
int smallest_window(const model_sizes *sizes, const cJSON *mapped, smallest_model *smallest, cJSON *warnings);

/**
 * Sets in `known` the {window, output} of each model of `mapped` the listing holds a window for, and forgets the one of
 * each it holds none for. *is_changed is whether that changed anything, *is_whole whether it holds every one of them;
 * 0 when memory runs out.
 */
int note_sizes(const cJSON *listing, const cJSON *mapped, cJSON *known, int *is_changed,
                       int *is_whole);

/** Adds to `ids` each model a size is known of that the listing does not hold; how many, or -1 when memory runs out. */
int add_unlisted_known(const model_sizes *sizes, cJSON *ids);

/** Forgets the size of every model that is neither among ids nor chosen, each NULL for none; whether there was any. */
int forget_other_sizes(cJSON *known, const cJSON *ids, const cJSON *chosen);

#endif
