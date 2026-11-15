#pragma once

#include "helper.h"
#include "map_render.h"
#include "route.h"
#include "screen.h"

/* Where the map screen gets its data. The screen does not know about the SD
 * card or the model: the app hands over the pieces once at start-up. */
typedef struct {
  map_tile_loader_t load; /* tiles; NULL: no map data at all */
  void *load_ctx;
  const route_t *(*route)(void);     /* NULL, or returns NULL until a route is loaded */
  void (*trail_copy)(trail_t *out);  /* a copy of the ride's breadcrumbs, may be NULL */
  void (*invalidate)(void);          /* the card was (re)mounted: forget cached tiles */
} map_screen_sources_t;

void map_screen_init(const map_screen_sources_t *src);

void draw_map_screen(u8g2_t *u8g2, const screen_data_t *d);

/* Canvas for map_render()/map_draw_path() on top of U8g2: a rectangle of the
 * display that starts at (ox, oy). The renderer already clips to the canvas size. */
typedef struct {
  u8g2_t *u8g2;
  int ox, oy;
} u8g2_canvas_t;

void u8g2_canvas_line(void *ctx, int x0, int y0, int x1, int y1);

/* The route and trail as callbacks for map_draw_path(). */
bool route_point_at(void *ctx, uint32_t i, double *lat, double *lon);
bool trail_point_at(void *ctx, uint32_t i, double *lat, double *lon);
