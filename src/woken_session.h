#ifndef WOKEN_SESSION_H
#define WOKEN_SESSION_H

#include <stddef.h>

#include "cJSON.h"

/**
 * What the user is told when the count arguments that follow `cc`, started in environment, wake a session `cc` started whose
 * front door has ended, NULL for any other. sessions is the folder of the settings files (session_file.h).
 *
 * @implNote No later front door can take its place: the address in the settings of the session holds a secret of its own.
 */
const char *told_of_woken_session(const cJSON *environment, const char *sessions, const char *const *arguments, size_t count);

#endif
