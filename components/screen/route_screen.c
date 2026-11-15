#include "route_screen.h"
#include "map_screen.h"
#include <math.h>
#include <stdio.h>

#define PREVIEW_X 7
#define PREVIEW_Y 35
#define PREVIEW_W 286
#define PREVIEW_H 178
#define PREVIEW_MARGIN 12
#define OFF_ROUTE_CHIP_M 50.f
#define M_PER_DEG 111194.93

static const route_t *(*route_source)(void);

void route_screen_init(const route_t *(*route)(void)) { route_source = route; }

/* The bounding box of a route does not change: remember it per route. */
typedef struct {
  const route_t *route;
  uint16_t n;
  double lat0, lat1, lon0, lon1;
} bbox_t;

static bbox_t bbox;

static void fit_bbox(const route_t *r) {
  if (bbox.route == r && bbox.n == r->n)
    return;
  bbox.route = r;
  bbox.n = r->n;
  bbox.lat0 = bbox.lon0 = 1e9;
  bbox.lat1 = bbox.lon1 = -1e9;
  for (uint16_t i = 0; i < r->n; i++) {
    const double lat = (double)r->pts[i].lat_e7 / 1e7, lon = (double)r->pts[i].lon_e7 / 1e7;
    if (lat < bbox.lat0) bbox.lat0 = lat;
    if (lat > bbox.lat1) bbox.lat1 = lat;
    if (lon < bbox.lon0) bbox.lon0 = lon;
    if (lon > bbox.lon1) bbox.lon1 = lon;
  }
}

static void draw_preview(u8g2_t *u8g2, const screen_data_t *d, const route_t *r) {
  fit_bbox(r);
  const double clat = (bbox.lat0 + bbox.lat1) / 2.0, clon = (bbox.lon0 + bbox.lon1) / 2.0;
  const double w_m = (bbox.lon1 - bbox.lon0) * M_PER_DEG * cos(clat * 0.017453292519943295);
  const double h_m = (bbox.lat1 - bbox.lat0) * M_PER_DEG;
  double m_per_px = fmax(w_m / (PREVIEW_W - 2 * PREVIEW_MARGIN), h_m / (PREVIEW_H - 2 * PREVIEW_MARGIN));
  if (m_per_px < 2.0)
    m_per_px = 2.0;

  const u8g2_canvas_t ctx = {u8g2, PREVIEW_X, PREVIEW_Y};
  const map_canvas_t cv = {(void *)&ctx, PREVIEW_W, PREVIEW_H, u8g2_canvas_line};
  const map_view_t view = {clat, clon, (float)m_per_px, 0.f};

  map_draw_path(&view, &cv, MAP_PATH_ROUTE, route_point_at, (void *)r, r->n);
  u8g2_SetDrawColor(u8g2, 0);
  map_draw_path(&view, &cv, MAP_PATH_ROUTE_CORE, route_point_at, (void *)r, r->n);
  u8g2_SetDrawColor(u8g2, 1);

  float x, y;
  /* start: a hollow square, end: a dot, so that the direction of the route is readable */
  if (map_project(&view, PREVIEW_W, PREVIEW_H, (double)r->pts[0].lat_e7 / 1e7,
                  (double)r->pts[0].lon_e7 / 1e7, &x, &y)) {
    u8g2_SetDrawColor(u8g2, 0);
    u8g2_DrawBox(u8g2, PREVIEW_X + (int)x - 5, PREVIEW_Y + (int)y - 5, 11, 11);
    u8g2_SetDrawColor(u8g2, 1);
    u8g2_DrawFrame(u8g2, PREVIEW_X + (int)x - 5, PREVIEW_Y + (int)y - 5, 11, 11);
  }
  if (map_project(&view, PREVIEW_W, PREVIEW_H, (double)r->pts[r->n - 1].lat_e7 / 1e7,
                  (double)r->pts[r->n - 1].lon_e7 / 1e7, &x, &y)) {
    u8g2_SetDrawColor(u8g2, 0);
    u8g2_DrawDisc(u8g2, PREVIEW_X + (int)x, PREVIEW_Y + (int)y, 7, U8G2_DRAW_ALL);
    u8g2_SetDrawColor(u8g2, 1);
    u8g2_DrawDisc(u8g2, PREVIEW_X + (int)x, PREVIEW_Y + (int)y, 5, U8G2_DRAW_ALL);
  }
  if (d->pos_known && map_project(&view, PREVIEW_W, PREVIEW_H, d->lat_deg, d->lon_deg, &x, &y)) {
    const int px = PREVIEW_X + (int)x, py = PREVIEW_Y + (int)y;
    if (px > PREVIEW_X && px < PREVIEW_X + PREVIEW_W && py > PREVIEW_Y && py < PREVIEW_Y + PREVIEW_H) {
      u8g2_SetDrawColor(u8g2, 0);
      u8g2_DrawCircle(u8g2, px, py, 7, U8G2_DRAW_ALL);
      u8g2_DrawDisc(u8g2, px, py, 6, U8G2_DRAW_ALL);
      u8g2_SetDrawColor(u8g2, 1);
      u8g2_DrawCircle(u8g2, px, py, 6, U8G2_DRAW_ALL);
      u8g2_DrawDisc(u8g2, px, py, 2, U8G2_DRAW_ALL);
    }
  }
}

void draw_route_screen(u8g2_t *u8g2, const screen_data_t *d) {
  const int W = u8g2_GetDisplayWidth(u8g2);
  char buf[24];

  u8g2_ClearBuffer(u8g2);
  draw_status_bar(u8g2, d);
  u8g2_DrawFrame(u8g2, 6, 34, W - 12, PREVIEW_H + 2);

  const route_t *route = route_source ? route_source() : NULL;
  if (!d->route_loaded || !route) {
    draw_hatch(u8g2, 20, 100, W - 40, 6);
    draw_hatch(u8g2, 20, 165, W - 40, 6);
    u8g2_SetDrawColor(u8g2, 0);
    u8g2_DrawBox(u8g2, 20, 106, W - 40, 59);
    u8g2_SetDrawColor(u8g2, 1);
    u8g2_DrawFrame(u8g2, 20, 106, W - 40, 59);
    u8g2_SetFont(u8g2, u8g2_font_5x7_tr);
    draw_centered(u8g2, "NO ROUTE", W / 2, 130);
    draw_centered(u8g2, d->sd_mounted ? "PUT ROUTE.GPX ON THE CARD" : "NO CARD", W / 2, 148);
    draw_bottom_strip(u8g2, d, SCREEN_ROUTE);
    return;
  }

  draw_preview(u8g2, d, route);
  if (d->route_on && d->route_off_m > OFF_ROUTE_CHIP_M)
    draw_chip(u8g2, "OFF ROUTE", PREVIEW_X + 5, PREVIEW_Y + 5);

  /* numbers */
  const int top = 34 + PREVIEW_H + 2 + 6; /* frame below the preview */
  u8g2_DrawFrame(u8g2, 6, top, W - 12, 369 - top);

  u8g2_SetFont(u8g2, u8g2_font_5x7_tr);
  u8g2_DrawStr(u8g2, 14, top + 16, "TO GO");
  if (d->route_on) {
    const double km = (double)d->route_remaining_m / 1000.0;
    snprintf(buf, sizeof buf, km < 100.0 ? "%.1f" : "%.0f", km);
    u8g2_SetFont(u8g2, u8g2_font_logisoso32_tn);
    u8g2_DrawStr(u8g2, 14, top + 56, buf);
    const int w = u8g2_GetStrWidth(u8g2, buf);
    u8g2_SetFont(u8g2, u8g2_font_5x7_tr);
    u8g2_DrawStr(u8g2, 14 + w + 4, top + 56, "KM");
  } else {
    draw_hatched_value(u8g2, "---", 14, 130, top + 56, 6);
  }

  u8g2_SetFont(u8g2, u8g2_font_5x7_tr);
  u8g2_DrawStr(u8g2, 14, top + 86, "OFF ROUTE");
  u8g2_DrawStr(u8g2, 96, top + 86, "DONE");
  u8g2_SetFont(u8g2, u8g2_font_logisoso16_tn);
  if (d->route_on && d->route_total_m > 0.f) {
    snprintf(buf, sizeof buf, "%.0f", (double)d->route_off_m);
    u8g2_DrawStr(u8g2, 14, top + 112, buf);
    const int w = u8g2_GetStrWidth(u8g2, buf);
    snprintf(buf, sizeof buf, "%.0f", 100.0 * (double)(d->route_total_m - d->route_remaining_m) / (double)d->route_total_m);
    u8g2_DrawStr(u8g2, 96, top + 112, buf);
    const int w2 = u8g2_GetStrWidth(u8g2, buf);
    u8g2_SetFont(u8g2, u8g2_font_5x7_tr);
    u8g2_DrawStr(u8g2, 14 + w + 3, top + 112, "M");
    u8g2_DrawStr(u8g2, 96 + w2 + 3, top + 112, "%");
  } else {
    u8g2_DrawStr(u8g2, 14, top + 112, "--");
    u8g2_DrawStr(u8g2, 96, top + 112, "--");
  }

  /* the way ahead: an arrow in a ring, relative to where we are heading */
  const int cx = W - 6 - 56, cy = top + 70, r = 46;
  u8g2_DrawCircle(u8g2, cx, cy, r, U8G2_DRAW_ALL);
  u8g2_DrawCircle(u8g2, cx, cy, r - 1, U8G2_DRAW_ALL);
  if (d->route_on) {
    const float rel = d->route_bearing_deg - (d->course_known ? d->course_deg : 0.f);
    draw_arrow(u8g2, cx, cy, 32, rel);
  }
  u8g2_SetFont(u8g2, u8g2_font_5x7_tr);
  draw_centered(u8g2, d->course_known ? "AHEAD IS UP" : "NORTH IS UP", cx, cy + r + 14);

  draw_bottom_strip(u8g2, d, SCREEN_ROUTE);
}
