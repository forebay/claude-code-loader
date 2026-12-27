#ifndef NOTHING_STARTED_H
#define NOTHING_STARTED_H

/** How the message of a refusal ends that stopped a launch. A page tells the same refusal before one, by unstarted_text. */
#define NOTHING_STARTED ", so nothing was started"

/** message without NOTHING_STARTED at its end, freed by the caller; NULL when memory runs out. */
char *unstarted_text(const char *message);

#endif
