#ifndef ENVIRONMENT_FULL_ID_H
#define ENVIRONMENT_FULL_ID_H

/**
 * A launch names a model of a provider by its full id, `<provider>:<id>`, since two providers may offer one id in two sizes.
 * The front door takes it in every request, and lists a model by it where two offer the same.
 */

/** The full id of the model the user's map holds under provider, released with spisor_memory_release; NULL when memory runs out. */
char *mapped_full_id(const char *provider, const char *model);

/** That of a model the front door names by id, which is the full one already where two providers offer it. */
char *listed_full_id(const char *provider, const char *id);

/** The id of the model alone, within full, as the user is shown it. */
const char *shown_id(const char *full);

/** Whether full is of a model of provider. */
int is_of_provider(const char *full, const char *provider);

/** Whether it would be if the provider were written in another case, as the front door does not take it. */
int is_of_provider_in_another_case(const char *full, const char *provider);

#endif
