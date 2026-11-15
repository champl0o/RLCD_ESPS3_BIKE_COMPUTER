#include "route.h"
#include <math.h>
#include <string.h>

#define EARTH_R_M 6371000.0
#define M_PER_DEG (EARTH_R_M * 3.14159265358979323846 / 180.0)
#define E7 1e7

static bool valid_latlon(double lat, double lon) {
  return isfinite(lat) && isfinite(lon) && lat >= -90.0 && lat <= 90.0 &&
         lon >= -180.0 && lon <= 180.0;
}

static route_pt_t to_pt(double lat, double lon) {
  route_pt_t p = {(int32_t)lround(lat * E7), (int32_t)lround(lon * E7)};
  return p;
}

/* Distance between two points; a flat approximation is within ~0.1% for the
 * spacing and segment lengths used here. */
static double dist_m(route_pt_t a, route_pt_t b) {
  double lat = ((double)a.lat_e7 + (double)b.lat_e7) / 2.0 / E7;
  double dy = ((double)b.lat_e7 - (double)a.lat_e7) / E7 * M_PER_DEG;
  double dx = ((double)b.lon_e7 - (double)a.lon_e7) / E7 * M_PER_DEG *
              cos(lat * 3.14159265358979323846 / 180.0);
  return hypot(dx, dy);
}

void route_init(route_t *r) {
  memset(r, 0, sizeof *r);
  r->min_step_m = ROUTE_MIN_STEP_M;
}

static void push(route_t *r, route_pt_t p) {
  r->cum_m[r->n] = r->n == 0 ? 0.f : r->cum_m[r->n - 1] + (float)dist_m(r->pts[r->n - 1], p);
  r->pts[r->n++] = p;
}

/* Keeps points 0, 2, 4, ... and doubles the spacing. */
static void thin(route_t *r) {
  uint16_t m = 0;
  for (uint16_t i = 0; i < r->n; i += 2) r->pts[m++] = r->pts[i];
  r->n = m;
  r->cum_m[0] = 0.f;
  for (uint16_t i = 1; i < m; i++)
    r->cum_m[i] = r->cum_m[i - 1] + (float)dist_m(r->pts[i - 1], r->pts[i]);
  r->min_step_m *= 2.f;
  r->thinned++;
}

void route_add(route_t *r, double lat, double lon) {
  if (!r || !valid_latlon(lat, lon)) return;
  route_pt_t p = to_pt(lat, lon);
  if (r->n == 0) {
    push(r, p);
    return;
  }
  if (dist_m(r->pts[r->n - 1], p) < (double)r->min_step_m) {
    r->pending = p;
    r->has_pending = true;
    return;
  }
  if (r->n == ROUTE_MAX_POINTS) {
    thin(r);
    if (dist_m(r->pts[r->n - 1], p) < (double)r->min_step_m) {
      r->pending = p;
      r->has_pending = true;
      return;
    }
  }
  push(r, p);
  r->has_pending = false;
}

void route_finish(route_t *r) {
  if (!r || !r->has_pending) return;
  r->has_pending = false;
  if (r->n < ROUTE_MAX_POINTS) {
    push(r, r->pending);
    return;
  }
  /* full: the end of the route matters more than the last kept point */
  r->pts[r->n - 1] = r->pending;
  r->cum_m[r->n - 1] = r->cum_m[r->n - 2] + (float)dist_m(r->pts[r->n - 2], r->pending);
}

float route_length_m(const route_t *r) { return r && r->n > 0 ? r->cum_m[r->n - 1] : 0.f; }

/* ---------- locating ---------- */

typedef struct {
  double dist, t;
  uint16_t seg;
} best_t;

/* Local plane around (lat0, lon0): x east, y north, metres. */
static void local_xy(route_pt_t p, double lat0, double lon0, double kx, double *x, double *y) {
  *x = ((double)p.lon_e7 / E7 - lon0) * M_PER_DEG * kx;
  *y = ((double)p.lat_e7 / E7 - lat0) * M_PER_DEG;
}

static void search(const route_t *r, double lat0, double lon0, double kx, uint16_t from,
                   uint16_t to, best_t *best) {
  for (uint16_t i = from; i < to; i++) {
    double ax, ay, bx, by;
    local_xy(r->pts[i], lat0, lon0, kx, &ax, &ay);
    local_xy(r->pts[i + 1], lat0, lon0, kx, &bx, &by);
    double dx = bx - ax, dy = by - ay;
    double len2 = dx * dx + dy * dy;
    double t = len2 > 0.0 ? -(ax * dx + ay * dy) / len2 : 0.0; /* the position is the origin */
    if (t < 0.0) t = 0.0;
    if (t > 1.0) t = 1.0;
    double px = ax + t * dx, py = ay + t * dy;
    double d = hypot(px, py);
    if (d < best->dist) {
      best->dist = d;
      best->t = t;
      best->seg = i;
    }
  }
}

void route_locate(const route_t *r, double lat, double lon, uint16_t hint, route_nav_t *out) {
  if (!out) return;
  memset(out, 0, sizeof *out);
  if (!r || r->n < 2 || !valid_latlon(lat, lon)) return;

  double kx = cos(lat * 3.14159265358979323846 / 180.0);
  uint16_t nseg = (uint16_t)(r->n - 1);
  best_t best = {INFINITY, 0.0, 0};

  if (hint < nseg) {
    /* the window is in metres along the route, not in points: thinning changes
       the spacing, and the other leg of an out-and-back route is far "along" */
    uint16_t from = hint;
    while (from > 0 && r->cum_m[hint] - r->cum_m[from] < ROUTE_WINDOW_M) from--;
    uint16_t to = (uint16_t)(hint + 1);
    while (to < nseg && r->cum_m[to] - r->cum_m[hint] < ROUTE_WINDOW_M) to++;
    search(r, lat, lon, kx, from, to, &best);
  }
  if (best.dist > (double)ROUTE_REACQUIRE_M) search(r, lat, lon, kx, 0, nseg, &best);

  double seg_len = (double)r->cum_m[best.seg + 1] - (double)r->cum_m[best.seg];
  double along = (double)r->cum_m[best.seg] + best.t * seg_len;
  out->valid = true;
  out->segment = best.seg;
  out->off_route_m = (float)best.dist;
  out->along_m = (float)along;
  out->remaining_m = (float)((double)route_length_m(r) - along);

  /* target: walk forward along the route; past the end the factor clamps to the last point */
  double want = along + (double)ROUTE_LOOKAHEAD_M;
  uint16_t i = best.seg;
  while (i + 1 < nseg && (double)r->cum_m[i + 1] < want) i++;
  double l = (double)r->cum_m[i + 1] - (double)r->cum_m[i];
  double f = l > 0.0 ? (want - (double)r->cum_m[i]) / l : 1.0;
  if (f < 0.0) f = 0.0;
  if (f > 1.0) f = 1.0;
  route_pt_t tp;
  tp.lat_e7 = r->pts[i].lat_e7 + (int32_t)lround(f * (r->pts[i + 1].lat_e7 - r->pts[i].lat_e7));
  tp.lon_e7 = r->pts[i].lon_e7 + (int32_t)lround(f * (r->pts[i + 1].lon_e7 - r->pts[i].lon_e7));
  out->target_lat = (double)tp.lat_e7 / E7;
  out->target_lon = (double)tp.lon_e7 / E7;

  double tx, ty;
  local_xy(tp, lat, lon, kx, &tx, &ty);
  double brg = atan2(tx, ty) * 180.0 / 3.14159265358979323846;
  if (brg < 0.0) brg += 360.0;
  if (tx == 0.0 && ty == 0.0) brg = 0.0;
  out->bearing_deg = (float)brg;
}

/* ---------- trail ---------- */

void trail_init(trail_t *t) { memset(t, 0, sizeof *t); }

bool trail_get(const trail_t *t, uint16_t i, double *lat, double *lon) {
  if (!t || i >= t->count) return false;
  route_pt_t p = t->pts[(t->head + i) % TRAIL_MAX_POINTS];
  if (lat) *lat = (double)p.lat_e7 / E7;
  if (lon) *lon = (double)p.lon_e7 / E7;
  return true;
}

void trail_add(trail_t *t, double lat, double lon) {
  if (!t || !valid_latlon(lat, lon)) return;
  route_pt_t p = to_pt(lat, lon);
  if (t->count > 0) {
    route_pt_t last = t->pts[(t->head + t->count - 1) % TRAIL_MAX_POINTS];
    if (dist_m(last, p) < (double)TRAIL_STEP_M) return;
  }
  if (t->count < TRAIL_MAX_POINTS) {
    t->pts[(t->head + t->count) % TRAIL_MAX_POINTS] = p;
    t->count++;
  } else {
    t->pts[t->head] = p;
    t->head = (uint16_t)((t->head + 1) % TRAIL_MAX_POINTS);
  }
}
