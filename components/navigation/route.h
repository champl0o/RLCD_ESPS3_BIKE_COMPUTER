#ifndef ROUTE_H
#define ROUTE_H

/* A planned route (from GPX) kept in memory, plus "where am I relative to it".
 * No ESP-IDF, no heap: the whole route is one fixed struct, so it is tested on
 * the host. A route longer than ROUTE_MAX_POINTS after spacing is thinned
 * (every second point is dropped and the minimum spacing doubles), so any
 * track fits and the shape stays within a few metres of the original. */

#include <stdbool.h>
#include <stdint.h>

#define ROUTE_MAX_POINTS 2048
#define ROUTE_MIN_STEP_M 8.0f      /* initial spacing between kept points */
#define ROUTE_LOOKAHEAD_M 80.0f    /* "where to go" target ahead along the route */
#define ROUTE_WINDOW_M 300.0f      /* search window around the previous segment, along the route */
#define ROUTE_REACQUIRE_M 150.0f   /* farther than this: search the whole route */
#define ROUTE_NO_HINT 0xFFFFu

typedef struct {
  int32_t lat_e7, lon_e7; /* degrees * 1e7: 1 cm resolution, half the size of two doubles */
} route_pt_t;

typedef struct {
  route_pt_t pts[ROUTE_MAX_POINTS];
  float cum_m[ROUTE_MAX_POINTS]; /* distance from the start to point i along the route */
  uint16_t n;
  float min_step_m;
  /* builder state */
  route_pt_t pending; /* last point seen but not kept (so that the end is never lost) */
  bool has_pending;
  unsigned thinned;   /* how many times the route was halved */
} route_t;

void route_init(route_t *r);
/* Invalid (non-finite / out of range) points are ignored. */
void route_add(route_t *r, double lat, double lon);
/* Appends the last point seen, if it was skipped by the spacing filter. */
void route_finish(route_t *r);
float route_length_m(const route_t *r);

typedef struct {
  bool valid;             /* false: route has fewer than 2 points or bad input */
  float off_route_m;      /* distance from the position to the route */
  float along_m;          /* distance from the start to the projection of the position */
  float remaining_m;      /* from the projection to the end */
  float bearing_deg;      /* from the position to the point ROUTE_LOOKAHEAD_M ahead, 0 = north */
  double target_lat, target_lon; /* that point */
  uint16_t segment;       /* matched segment, pass it back as the hint next time */
} route_nav_t;

/* hint = previous segment or ROUTE_NO_HINT. With a hint only a window around it
 * is searched (an out-and-back route does not flip to the other leg); if the
 * result is farther than ROUTE_REACQUIRE_M the whole route is searched. */
void route_locate(const route_t *r, double lat, double lon, uint16_t hint, route_nav_t *out);

/* ---- breadcrumbs: the last positions of this ride ---- */

#define TRAIL_MAX_POINTS 256
#define TRAIL_STEP_M 15.0f

typedef struct {
  route_pt_t pts[TRAIL_MAX_POINTS];
  uint16_t head;  /* index of the oldest point */
  uint16_t count;
} trail_t;

void trail_init(trail_t *t);
void trail_add(trail_t *t, double lat, double lon); /* kept only if TRAIL_STEP_M from the last */
/* i = 0 is the oldest point; false if i >= count */
bool trail_get(const trail_t *t, uint16_t i, double *lat, double *lon);

#endif
