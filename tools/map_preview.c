/* Host map viewer: reads .bkm tiles from a directory and draws a 300x400 view to PNG.
 *
 *   cc -std=c11 -O2 -Wall -Icomponents/map tools/map_preview.c \
 *      components/map/bkm.c components/map/map_geo.c components/map/map_clip.c \
 *      components/map/map_render.c -lm -o tools/out/map_preview
 *   tools/out/map_preview tools/out/map 49.8397 24.0297 4 tools/out/preview.png [heading_deg [route.gpx]]
 *
 * With a GPX file the route is drawn as on the board (wide line) and the first
 * third of it again as a dotted "trail". Build it with -Icomponents/gpx
 * -Icomponents/navigation tools... components/gpx/gpx.c components/navigation/route.c *
 * For the Mac only; not part of the firmware. */
#include "map_bitmap.h"
#include "gpx.h"
#include "map_render.h"
#include "route.h"
#include <errno.h>

#define W 300
#define H 400
#define TILE_BUF 65536

typedef struct {
  const char *dir;
} dir_ctx_t;

static size_t load_from_dir(void *ctx, int z, int32_t x, int32_t y, uint8_t *buf,
                            size_t cap) {
  const dir_ctx_t *c = ctx;
  char path[1024];
  int n = snprintf(path, sizeof path, "%s/%d/%d/%d.bkm", c->dir, z, (int)x, (int)y);
  if (n < 0 || (size_t)n >= sizeof path) return 0;
  FILE *f = fopen(path, "rb");
  if (!f) return 0;
  /* cap+1: a file larger than the buffer yields len > cap, not a silently truncated tile */
  size_t len = fread(buf, 1, cap, f);
  int extra = fgetc(f);
  fclose(f);
  return extra != EOF ? cap + 1 : len;
}

static route_t g_route;
static trail_t g_trail;

static void on_gpx_point(void *ctx, double lat, double lon) {
  (void)ctx;
  route_add(&g_route, lat, lon);
  trail_add(&g_trail, lat, lon);
}

static bool load_gpx(const char *path) {
  FILE *f = fopen(path, "rb");
  if (!f) return false;
  route_init(&g_route);
  trail_init(&g_trail);
  gpx_parser_t p;
  gpx_init(&p, on_gpx_point, NULL);
  uint8_t chunk[512];
  size_t n;
  while ((n = fread(chunk, 1, sizeof chunk, f)) > 0) gpx_feed(&p, chunk, n);
  fclose(f);
  route_finish(&g_route);
  fprintf(stderr, "gpx: %u points, %u rejected, route %u points, %.0f m\n", p.points,
          p.rejected, g_route.n, (double)route_length_m(&g_route));
  return g_route.n >= 2;
}

static bool route_pt_get(void *ctx, uint32_t i, double *lat, double *lon) {
  const route_t *r = ctx;
  if (i >= r->n) return false;
  *lat = r->pts[i].lat_e7 / 1e7;
  *lon = r->pts[i].lon_e7 / 1e7;
  return true;
}

static bool trail_pt_get(void *ctx, uint32_t i, double *lat, double *lon) {
  return trail_get(ctx, (uint16_t)i, lat, lon);
}

static uint8_t g_px[W * H];
static uint8_t g_tile[TILE_BUF];

int main(int argc, char **argv) {
  if (argc < 6 || argc > 8) {
    fprintf(stderr, "usage: %s tile_dir lat lon metres_per_pixel out.png [heading_deg [route.gpx]]\n", argv[0]);
    return 2;
  }
  char *end;
  map_view_t v = {0};
  v.lat = strtod(argv[2], &end);
  if (*end) { fprintf(stderr, "bad lat\n"); return 2; }
  v.lon = strtod(argv[3], &end);
  if (*end) { fprintf(stderr, "bad lon\n"); return 2; }
  v.m_per_px = strtof(argv[4], &end);
  if (*end) { fprintf(stderr, "bad scale\n"); return 2; }

  if (argc >= 7) {
    v.heading_deg = strtof(argv[6], &end);
    if (*end) { fprintf(stderr, "bad heading\n"); return 2; }
  }
  bool have_route = argc == 8 && load_gpx(argv[7]);

  map_bitmap_t bm;
  bm_init(&bm, W, H, g_px);
  dir_ctx_t dc = {argv[1]};
  map_tile_source_t src = {load_from_dir, &dc, g_tile, sizeof g_tile};
  map_canvas_t cv = {&bm, W, H, bm_canvas_line};
  map_stats_t st;
  map_status_t rc = map_render(&v, &src, &cv, &st);
  if (rc != MAP_OK) {
    fprintf(stderr, "map_render failed: %d\n", (int)rc);
    return 1;
  }
  fprintf(stderr, "tiles drawn=%u missing=%u corrupt=%u lines=%u\n", st.tiles_drawn,
          st.tiles_missing, st.tiles_corrupt, st.lines);

  if (have_route) {
    map_draw_path(&v, &cv, MAP_PATH_ROUTE, route_pt_get, &g_route, g_route.n);
    map_draw_path(&v, &cv, MAP_PATH_TRAIL, trail_pt_get, &g_trail, g_trail.count / 3);
    map_canvas_t white = {&bm, W, H, bm_canvas_line_white};
    map_draw_path(&v, &white, MAP_PATH_ROUTE_CORE, route_pt_get, &g_route, g_route.n);
  }

  FILE *f = fopen(argv[5], "wb");
  if (!f || bm_write_png(&bm, f) != 0 || fclose(f) != 0) {
    fprintf(stderr, "cannot write %s: %s\n", argv[5], strerror(errno));
    return 1;
  }
  return 0;
}
