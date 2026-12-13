#include "ui.h"
#include "esp_timer.h"
#include "gps.h"
#include "map_screen.h"
#include "map_sd.h"
#include "navigation.h"
#include "route_screen.h"
#include <stdint.h>

#define SCREEN_TAG "screen"

static uint32_t frame = 0;

static TaskHandle_t ui_task_handle = NULL;

/* The GPS screen reads the receiver directly: the diagnostics matter exactly
 * when there is no fix and the GPS callback stays quiet. */
_Static_assert(SCREEN_GPS_SATS == GPS_MAX_SATS, "GPS screen bars != satellites");

static void fill_gps_diag(screen_data_t *s) {
  gps_diag_t g;
  gps_get_diag(&g);

  s->nmea_alive = g.alive;
  s->rmc_status = g.rmc_status;
  s->gga_quality = g.gga_quality;
  s->fix_type = g.fix_type;
  s->sats_in_view = g.sats_in_view;
  s->sats_used = g.sats_used;
  s->sat_count = g.sat_count;
  for (int i = 0; i < g.sat_count; i++) {
    s->sat_prn[i] = g.sats[i].prn;
    s->sat_snr[i] = g.sats[i].snr;
    s->sat_used[i] = g.sats[i].used;
  }
  s->nmea_ok = g.sentences_ok;
  s->nmea_bad = g.checksum_errors;
  s->ttff_known = g.first_fix_us != 0;
  s->ttff_s = (uint32_t)(g.first_fix_us / 1000000LL);
}

void ui_init_screen(void) {
  screen_init();

  map_sd_init();
  const map_screen_sources_t map_sources = {
      .load = map_sd_loader(),
      .load_ctx = map_sd_loader_ctx(),
      .route = route_sd_get,
      .trail_copy = model_trail_copy,
      .invalidate = map_sd_invalidate,
  };
  map_screen_init(&map_sources);
  route_screen_init(route_sd_get);

  ui_task_handle = xTaskGetCurrentTaskHandle();
}

void ui_notify(uint32_t bits) {
  if (ui_task_handle != NULL)
    xTaskNotify(ui_task_handle, bits, eSetBits);
}

#ifdef UI_DEMO_STATES
/* Bench-only screen preview (build with -DUI_DEMO_STATES): every 3 s
 * cycles through states and banners that no logic produces yet. */
static void demo_override(screen_data_t *s) {
  static const struct {
    ride_ui_state_t state;
    banner_t banner;
    bool recording;
    bool paused;
  } steps[] = {
      {UI_RIDE_READY, BANNER_NONE, false, false},
      {UI_RIDE_READY, BANNER_NO_CARD, false, false},
      {UI_RIDE_READY, BANNER_NO_TIME, false, false},
      {UI_RIDE_READY, BANNER_START_FAILED, false, false},
      {UI_RIDE_RIDING, BANNER_NONE, true, false},
      {UI_RIDE_PAUSED, BANNER_NONE, true, true},
      {UI_RIDE_SUMMARY, BANNER_NONE, false, false},
  };
  const int n = sizeof(steps) / sizeof(steps[0]);
  const int i = (int)((esp_timer_get_time() / 3000000LL) % n);

  s->ui_state = steps[i].state;
  s->banner = steps[i].banner;
  s->recording = steps[i].recording;
  s->paused = steps[i].paused;
  s->hint_visible = true;
}
#endif

void ui_draw_current_screen(void) {
  screen_data_t snapshot;
  model_snapshot(&snapshot);
#ifdef UI_DEMO_STATES
  demo_override(&snapshot);
#endif

  snapshot.uptime_s = (uint32_t)(esp_timer_get_time() / 1000000LL);
  fill_gps_diag(&snapshot);

  int64_t dt =
      screen_draw(&snapshot, snapshot.current_screen); // draw current later

  if ((frame % 10) == 0) {
    ESP_LOGI(
        SCREEN_TAG,
        "frame %lu: SendBuffer took %lld us (max %.1f fps), %.2f C, %.1f %%RH",
        (unsigned long)frame, (long long)dt,
        dt > 0 ? 1000000.0 / (double)dt : 0.0, snapshot.temp_c,
        snapshot.humidity_pct);
  }
  frame++;
}
