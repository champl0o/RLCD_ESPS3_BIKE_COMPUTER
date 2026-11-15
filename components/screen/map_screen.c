#include "map_screen.h"
#include <math.h>
#include <stdio.h>

/* Map area inside the frame (6,34)-(W-6,301): 286 x 265 pixels at (7,35). */
#define MAP_X 7
#define MAP_Y 35
#define MAP_W 286
#define MAP_H 265

/* Metres per pixel for the zoom levels (index = screen_data_t.map_zoom); the
 * tiles are z=15, a street is still readable at 8 m/px. */
static const float ZOOM_M_PER_PX[MAP_ZOOM_LEVELS] = {2.f, 4.f, 8.f};

static map_screen_sources_t src;
static uint8_t tile_buf[8192]; /* working buffer for one tile (the SD loader needs it this large) */
static trail_t trail;
static bool sd_was_mounted;

void map_screen_init(const map_screen_sources_t *s) {
  if (s)
    src = *s;
}

void u8g2_canvas_line(void *ctx, int x0, int y0, int x1, int y1) {
  const u8g2_canvas_t *c = ctx;
  u8g2_DrawLine(c->u8g2, c->ox + x0, c->oy + y0, c->ox + x1, c->oy + y1);
}

bool route_point_at(void *ctx, uint32_t i, double *lat, double *lon) {
  const route_t *r = ctx;
  if (i >= r->n)
    return false;
  *lat = (double)r->pts[i].lat_e7 / 1e7;
  *lon = (double)r->pts[i].lon_e7 / 1e7;
  return true;
}

bool trail_point_at(void *ctx, uint32_t i, double *lat, double *lon) {
  return trail_get(ctx, (uint16_t)i, lat, lon);
}

/* A plate with a message in the middle of the map area. */
static void draw_plate(u8g2_t *u8g2, const char *line1, const char *line2) {
  const int W = u8g2_GetDisplayWidth(u8g2);
  draw_hatch(u8g2, 20, 130, W - 40, 6);
  draw_hatch(u8g2, 20, 195, W - 40, 6);
  u8g2_SetDrawColor(u8g2, 0);
  u8g2_DrawBox(u8g2, 20, 136, W - 40, 59);
  u8g2_SetDrawColor(u8g2, 1);
  u8g2_DrawFrame(u8g2, 20, 136, W - 40, 59);
  u8g2_SetFont(u8g2, u8g2_font_5x7_tr);
  draw_centered(u8g2, line1, W / 2, line2 ? 160 : 170);
  if (line2)
    draw_centered(u8g2, line2, W / 2, 178);
}

/* Largest "round" length whose bar is at most 90 px. */
static void draw_scale_bar(u8g2_t *u8g2, float m_per_px) {
  static const int LENGTHS[] = {20, 50, 100, 200, 500, 1000, 2000, 5000};
  int len = LENGTHS[0];
  for (unsigned i = 0; i < sizeof LENGTHS / sizeof LENGTHS[0]; i++)
    if ((float)LENGTHS[i] / m_per_px <= 90.f)
      len = LENGTHS[i];
  const int px = (int)lroundf((float)len / m_per_px);
  char label[24];
  if (len >= 1000)
    snprintf(label, sizeof label, "%d KM", len / 1000);
  else
    snprintf(label, sizeof label, "%d M", len);

  u8g2_SetFont(u8g2, u8g2_font_5x7_tr);
  const int x = MAP_X + 5, y = MAP_Y + MAP_H - 6;
  const int w = px + 8 + u8g2_GetStrWidth(u8g2, label) + 6;
  u8g2_SetDrawColor(u8g2, 0);
  u8g2_DrawBox(u8g2, x - 3, y - 12, w, 16);
  u8g2_SetDrawColor(u8g2, 1);
  u8g2_DrawHLine(u8g2, x, y, px + 1);
  u8g2_DrawVLine(u8g2, x, y - 3, 4);
  u8g2_DrawVLine(u8g2, x + px, y - 3, 4);
  u8g2_DrawStr(u8g2, x + px + 5, y - 2, label);
}

/* The compass: a ring with an "N" that sits in the direction of north. */
static void draw_north(u8g2_t *u8g2, float heading_deg) {
  const int cx = MAP_X + MAP_W - 22, cy = MAP_Y + 22;
  const float a = heading_deg * 0.01745329252f;
  const int nx = cx + (int)lroundf(-sinf(a) * 11.f);
  const int ny = cy + (int)lroundf(-cosf(a) * 11.f);
  u8g2_SetDrawColor(u8g2, 0);
  u8g2_DrawDisc(u8g2, cx, cy, 17, U8G2_DRAW_ALL);
  u8g2_SetDrawColor(u8g2, 1);
  u8g2_DrawCircle(u8g2, cx, cy, 16, U8G2_DRAW_ALL);
  u8g2_DrawDisc(u8g2, nx, ny, 6, U8G2_DRAW_ALL);
  u8g2_SetDrawColor(u8g2, 0);
  u8g2_SetFont(u8g2, u8g2_font_5x7_tr);
  u8g2_DrawStr(u8g2, nx - 2, ny + 3, "N");
  u8g2_SetDrawColor(u8g2, 1);
}

/* Where we are: an arrow when we know where we go, a dot when we do not. */
static void draw_me(u8g2_t *u8g2, bool heading_up) {
  const int cx = MAP_X + MAP_W / 2, cy = MAP_Y + MAP_H / 2;
  if (heading_up) {
    u8g2_SetDrawColor(u8g2, 0);
    draw_arrow(u8g2, cx, cy, 13, 0.f);
    u8g2_SetDrawColor(u8g2, 1);
    draw_arrow(u8g2, cx, cy, 10, 0.f);
  } else {
    u8g2_SetDrawColor(u8g2, 0);
    u8g2_DrawDisc(u8g2, cx, cy, 8, U8G2_DRAW_ALL);
    u8g2_SetDrawColor(u8g2, 1);
    u8g2_DrawDisc(u8g2, cx, cy, 5, U8G2_DRAW_ALL);
  }
}

static void draw_speed_stripe(u8g2_t *u8g2, const screen_data_t *d) {
  const int W = u8g2_GetDisplayWidth(u8g2);
  char buf[32];

  u8g2_DrawBox(u8g2, 6, 308, W - 12, 61);
  u8g2_SetDrawColor(u8g2, 0);
  u8g2_SetFont(u8g2, u8g2_font_5x7_tr);
  u8g2_DrawStr(u8g2, 16, 358, "KM/H");
  if (d->route_on) {
    snprintf(buf, sizeof buf, "%.1f KM TO GO", (double)d->route_remaining_m / 1000.0);
    u8g2_DrawStr(u8g2, 16, 326, buf);
  }
  if (d->gps_valid)
    snprintf(buf, sizeof buf, "%.1f", (double)d->speed_kmh);
  else
    snprintf(buf, sizeof buf, "--.-");
  u8g2_SetFont(u8g2, u8g2_font_logisoso32_tn);
  draw_right(u8g2, buf, W - 16, 358);
  u8g2_SetDrawColor(u8g2, 1);
}

void draw_map_screen(u8g2_t *u8g2, const screen_data_t *d) {
  const int W = u8g2_GetDisplayWidth(u8g2);

  u8g2_ClearBuffer(u8g2);
  draw_status_bar(u8g2, d);
  u8g2_DrawFrame(u8g2, 6, 34, W - 12, 267);

  /* a card that came back may now have tiles that were "absent" a minute ago */
  if (d->sd_mounted && !sd_was_mounted && src.invalidate)
    src.invalidate();
  sd_was_mounted = d->sd_mounted;

  const float m_per_px = ZOOM_M_PER_PX[d->map_zoom < MAP_ZOOM_LEVELS ? d->map_zoom : 1];
  const bool heading_up = d->course_known;
  const char *chip = NULL;

  if (!d->pos_known) {
    draw_plate(u8g2, "WAITING FOR GPS", NULL);
  } else if (!src.load) {
    draw_plate(u8g2, "MAP NOT AVAILABLE", NULL);
  } else {
    const u8g2_canvas_t canvas_ctx = {u8g2, MAP_X, MAP_Y};
    const map_canvas_t cv = {(void *)&canvas_ctx, MAP_W, MAP_H, u8g2_canvas_line};
    const map_view_t view = {d->lat_deg, d->lon_deg, m_per_px,
                             heading_up ? d->course_deg : 0.f};
    const map_tile_source_t ts = {src.load, src.load_ctx, tile_buf, sizeof tile_buf};
    map_stats_t st;

    u8g2_SetDrawColor(u8g2, 1);
    if (map_render(&view, &ts, &cv, &st) == MAP_OK && st.tiles_drawn == 0)
      chip = d->sd_mounted ? "NO MAP HERE" : "NO CARD";

    const route_t *route = src.route ? src.route() : NULL;
    if (route) {
      /* a black band with a white core: stands out from the streets of any density */
      map_draw_path(&view, &cv, MAP_PATH_ROUTE, route_point_at, (void *)route, route->n);
      u8g2_SetDrawColor(u8g2, 0);
      map_draw_path(&view, &cv, MAP_PATH_ROUTE_CORE, route_point_at, (void *)route, route->n);
      u8g2_SetDrawColor(u8g2, 1);
    }
    if (src.trail_copy) {
      src.trail_copy(&trail);
      map_draw_path(&view, &cv, MAP_PATH_TRAIL, trail_point_at, &trail, trail.count);
    }

    draw_me(u8g2, heading_up);
    draw_north(u8g2, heading_up ? d->course_deg : 0.f);
    draw_scale_bar(u8g2, m_per_px);
    if (!chip && !d->gps_valid)
      chip = "NO FIX";
    if (chip)
      draw_chip(u8g2, chip, MAP_X + 5, MAP_Y + 5);
  }

  draw_speed_stripe(u8g2, d);
  draw_bottom_strip(u8g2, d, SCREEN_MAP);
}
