#ifndef MAP_RENDER_H
#define MAP_RENDER_H

/* Vector map renderer (docs/map-design.md, section 7). No ESP-IDF dependency:
 * tiles are read through a loader function, drawing goes through a canvas that
 * is implemented on top of U8g2 on the board and writes to a bitmap on the host. */

#include "bkm.h"
#include "map_clip.h"
#include "map_geo.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Maximum tiles per view: 4 m/pixel gives ~2x3, 8 m/pixel up to 4x5; a rotated
 * view needs the box around the whole circle, up to 6x6 at 8 m/pixel. */
#define MAP_MAX_TILES 36
#define MAP_MAX_CANVAS_DIM 4096

typedef enum {
  MAP_OK = 0,
  MAP_ERR_ARG,   /* NULL, zero sizes, non-finite lat/lon/scale */
  MAP_ERR_RANGE, /* view needs more than MAP_MAX_TILES tiles */
} map_status_t;

/* Canvas. line() only receives coordinates inside [0,width-1]x[0,height-1]
 * (the renderer does the clipping) and draws a 1-pixel black segment. */
typedef struct {
  void *ctx;
  int width;
  int height;
  void (*line)(void *ctx, int x0, int y0, int x1, int y1);
} map_canvas_t;

/* Screen centre = (lat, lon); m_per_px = metres per pixel. heading_deg is the
 * compass direction that points UP on the screen (0 = north up, 90 = east up,
 * i.e. "heading up" for a rider going east). */
typedef struct {
  double lat;
  double lon;
  float m_per_px;
  float heading_deg;
} map_view_t;

/* Returns the number of tile bytes written to buf (<= cap), 0 if the tile is absent. */
typedef size_t (*map_tile_loader_t)(void *ctx, int z, int32_t x, int32_t y,
                                    uint8_t *buf, size_t cap);

typedef struct {
  map_tile_loader_t load;
  void *ctx;
  uint8_t *buf; /* working buffer for one tile, owned by the caller */
  size_t cap;
} map_tile_source_t;

typedef struct {
  unsigned tiles_drawn;
  unsigned tiles_missing; /* loader returned 0 */
  unsigned tiles_corrupt; /* failed bkm_open() validation */
  unsigned lines;         /* calls to canvas->line */
} map_stats_t;

/* Corrupt and missing tiles are not an error: they are only counted in stats
 * (stats may be NULL). */
map_status_t map_render(const map_view_t *view, const map_tile_source_t *src,
                        const map_canvas_t *canvas, map_stats_t *stats);

/* ---- overlays: a polyline given in lat/lon (a planned route, the ride trail),
 * drawn with the same view as the tiles. The path is a plain callback so that
 * the renderer does not depend on how the points are stored. ---- */

typedef enum {
  MAP_PATH_ROUTE,      /* solid band 5 pixels wide: must stand out from the streets */
  MAP_PATH_ROUTE_CORE, /* the same line 1 pixel wide: draw it in white over the band, so the
                          route is a "cased" line that is visible on any background */
  MAP_PATH_TRAIL, /* dotted, 1 pixel: where we have been */
} map_path_kind_t;

/* Returns false if there is no point i; i runs from 0 to count-1. */
typedef bool (*map_point_fn_t)(void *ctx, uint32_t i, double *lat, double *lon);

map_status_t map_draw_path(const map_view_t *view, const map_canvas_t *canvas,
                           map_path_kind_t kind, map_point_fn_t get, void *ctx,
                           uint32_t count);

/* Where a point lands on a canvas of width x height for this view (the same
 * placement as map_draw_path). false if the arguments are invalid; the point may
 * be outside the canvas. */
bool map_project(const map_view_t *view, int width, int height, double lat,
                 double lon, float *x, float *y);

#endif
