#ifndef ENVIRONMENT_PROVIDERS_H
#define ENVIRONMENT_PROVIDERS_H

/**
 * The plugins that bring models of other vendors, as one session has them. Each text holds ids joined by commas and is
 * NULL for none: `awaited` may still join, `not_installed` is enabled and not there, `installed_since` and
 * `enabled_since` came only after the session began.
 */
typedef struct session_providers {
    /** Whether the user enabled one that is installed. */
    int is_any_enabled;
    /** Whether one serves the session now. */
    int is_any_ready;
    /** Whether the session began with one, wherever it is now. */
    int is_any_planned;
    const char *awaited;
    const char *not_installed;
    const char *installed_since;
    const char *enabled_since;
} session_providers;

#endif
