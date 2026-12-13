#pragma once

#include "ui_text.h"
#include <stdbool.h>
#include <stdint.h>

typedef enum {
  SCREEN_MINIMAL = 0,
  SCREEN_DETAILED,
  SCREEN_MAP,
  SCREEN_ROUTE,
  SCREEN_GPS,
  SCREEN_COUNT
} current_screen_t;

#define SCREEN_GPS_SATS 16 /* bars on the GPS screen, = GPS_MAX_SATS */

#define MAP_ZOOM_LEVELS                                                        \
  3 /* scale steps on the map screen, see map_screen.c                         \
     */

typedef struct {
  /* Climate */
  bool temp_valid;
  bool humidity_valid;
  float temp_c;
  float humidity_pct;

  /* Battery */
  bool battery_valid;
  int battery_mv;
  int battery_pct;

  /* System */
  uint32_t uptime_s;
  bool update_available;

  /* BLE data*/
  uint16_t hr_bpm;
  bool hr_contact_supported;
  bool hr_contact_detected;
  bool hr_valid;
  int64_t hr_updated_us;

  /* SD */
  bool sd_mounted;
  bool sd_usage_valid;
  uint64_t sd_total_bytes;
  uint64_t sd_used_bytes;

  /* RTC */
  bool rtc_valid;
  uint8_t rtc_hour, rtc_min, rtc_sec, rtc_day, rtc_month, rtc_year;

  /* The ride from the UI's point of view: what to show, not how to count it. */
  bool recording;
  bool paused;
  bool summary;             /* show the summary after stopping */
  banner_t banner;          /* start-error banner, BANNER_NONE means none */
  ride_ui_state_t ui_state; /* derived in model_snapshot */
  bool hint_visible;        /* derived in model_snapshot */

  /* GPS + ride */
  bool gps_valid;
  bool rtc_synced;
  uint8_t utc_hh, utc_mm, utc_ss;
  uint8_t utc_day, utc_month, utc_year;
  uint8_t satellites;
  float hdop;
  double lat_deg, lon_deg;
  float speed_kmh;
  float max_speed_kmh;
  double average_speed;
  double dist_m; /* distance and moving time are always valid — they are
                    accumulated */
  uint32_t moving_s;

  /* Position and direction for the map: the last known fix stays after the
   * signal is lost. The course is kept when we stop (it is not reliable at
   * walking speed), so that the map does not spin at a red light. */
  bool pos_known;
  bool course_known;
  float course_deg;

  /* Route from GPX (route_loaded), and where we are relative to it (route_on).
   */
  bool route_loaded;
  bool route_on;
  float route_total_m, route_remaining_m, route_off_m, route_bearing_deg;

  uint8_t map_zoom; /* index into the map scale table in map_screen.c */

  /* GPS screen: receiver diagnostics, copied by ui.c from gps_get_diag().
   * They are valid with or without a fix. */
  bool nmea_alive;  /* a good NMEA sentence within the last 3 s */
  char rmc_status;  /* 'A', 'V', 0 = no $GPRMC yet */
  uint8_t gga_quality;
  uint8_t fix_type; /* 1 none, 2 2D, 3 3D, 0 unknown */
  uint8_t sats_in_view;
  uint8_t sats_used;
  uint8_t sat_count;
  uint8_t sat_prn[SCREEN_GPS_SATS];
  int8_t sat_snr[SCREEN_GPS_SATS]; /* dB-Hz, -1 = not tracked */
  bool sat_used[SCREEN_GPS_SATS];
  uint32_t nmea_ok, nmea_bad;
  bool ttff_known;
  uint32_t ttff_s; /* boot to first fix */

  current_screen_t current_screen;
} screen_data_t;

void screen_init(void);

int64_t screen_draw(const screen_data_t *d, current_screen_t screen);
