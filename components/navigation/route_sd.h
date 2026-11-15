#pragma once

#include "route.h"
#include <stdbool.h>

#define ROUTE_SD_PATH "/sdcard/route.gpx"

/* Called once from the loader task when it finishes: ok = the route is ready
 * (at least two points) and route_sd_get() now returns it. The callback only
 * posts an event, it does not touch the model. */
typedef void (*route_sd_done_cb_t)(bool ok);

/* Starts reading ROUTE_SD_PATH in its own task (the file can be large, the SD
 * card slow). Does nothing if a route is already loaded or being loaded; if
 * the file is missing or has no route the next call tries again. */
void route_sd_start(route_sd_done_cb_t on_done);

/* NULL until a route has been loaded. The route never changes after that, so
 * the pointer can be read from any task without a lock. */
const route_t *route_sd_get(void);
