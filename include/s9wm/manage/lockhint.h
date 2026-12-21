#ifndef S9WM_MANAGE_LOCKHINT_H
#define S9WM_MANAGE_LOCKHINT_H

#include <stdbool.h>

/* Report the session lock to logind; a no-op when built without sd-bus. */
void lockhint_set(bool locked);

#endif
