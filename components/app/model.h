#pragma once
#include "esp_err.h"
#include "gps.h"
#include "route.h"
#include "screen.h"
#include "trip.h"
#include <stdbool.h>
#include <stdint.h>
#include <time.h>

/* ---- General ---- */
esp_err_t model_init(void);
void model_snapshot(screen_data_t *out);

/* ---- Screens and navigation between them ---- */
void model_next_screen(void);
void model_reset_screen(void);
current_screen_t model_current_screen(void);
void model_set_update_available(bool available);

/* ---- Sensors: climate, battery ---- */
void model_set_climate(float temp_c, float humidity_pct, bool valid);
void model_set_battery(int mv, int pct, bool valid);
void model_get_battery(int *mv, int *pct, bool *valid);

/* ---- Time: RTC and GPS time ---- */
void model_set_rtc(const struct tm *now, bool valid);
void model_set_rtc_synced(bool);
bool model_fit_time(uint32_t *out);
bool model_gps_time_for_rtc(struct tm *out);

/* ---- SD card ---- */
void model_set_sd_mounted(bool mounted);
void model_set_sd_usage(uint64_t total_bytes, uint64_t used_bytes, bool valid);
bool model_sd_mounted(void);

/* ---- BLE heart rate ---- */
void model_set_hr(uint16_t bpm, bool contact_supported, bool contact_detected);
void model_clear_hr(void);
bool model_hr_bpm(uint8_t *out);

/* ---- GPS and trip ---- */
void model_apply_gps(const gps_data_t *gps, const trip_t *trip_data);

/* ---- Ride state: recording, pause, summary, UI hints ---- */
void model_set_recording(bool recording); /* false also clears the pause */
void model_set_paused(bool paused);
void model_set_summary(bool summary);
void model_set_banner(banner_t banner); /* fades by itself after UI_BANNER_US */
void model_note_press(int64_t now_us);
bool model_recording(void);
bool model_paused(void);
bool model_summary(void);
void model_get_recording_paused_summary(bool *recording, bool *paused,
                                        bool *summary);

/* ---- Map and route ---- */
void model_set_route(bool loaded, float total_m);
void model_set_route_nav(
    const route_nav_t *nav); /* NULL: not on a route (no route or no fix) */
void model_trail_copy(trail_t *out);
void model_cycle_map_zoom(void);
