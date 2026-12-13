#pragma once

#include <stdbool.h>
#include <stdint.h>

/* Ride state from the screen's point of view. Pure logic without ESP-IDF so the texts and
 * the hint display rules can be tested on the host. */
typedef enum {
  UI_RIDE_READY = 0, /* no recording */
  UI_RIDE_RIDING,    /* recording in progress */
  UI_RIDE_PAUSED,    /* recording paused */
  UI_RIDE_SUMMARY,   /* summary after stopping */
} ride_ui_state_t;

typedef enum {
  BANNER_NONE = 0,
  BANNER_NO_CARD,
  BANNER_NO_TIME,
  BANNER_START_FAILED,
} banner_t;

#define UI_HINT_AFTER_PRESS_US 3000000 /* how long the hint lives after a press */
#define UI_HINT_AT_BOOT_US 10000000    /* and how long after device start */
#define UI_BANNER_US 3000000           /* how long the start-error banner stays */

const char *ui_hint(ride_ui_state_t state);

/* Title of the summary screen. The recorder reports no result yet, so it must
 * not claim the ride was saved. */
const char *ui_summary_title(void);

/* NULL for BANNER_NONE. */
const char *ui_banner_title(banner_t banner);
const char *ui_banner_reason(banner_t banner);

/* The summary always shows its hint; the other states — at start and for 3 s after
 * a press. last_press_us == 0 means "never pressed". */
bool ui_hint_visible(ride_ui_state_t state, int64_t now_us,
                     int64_t boot_grace_end_us, int64_t last_press_us);

/* GPS screen: a rough grade of the signal from the strongest satellites.
 * Thresholds are C/N0 in dB-Hz: open sky gives 35..50; below ~30 a cold start
 * hardly decodes the orbit data; below ~20 on every satellite at once the sky
 * is blocked or someone is jamming L1. */
#define UI_GPS_TOP_SATS 4 /* a fix needs 4 satellites */
#define UI_GPS_SNR_OK 30
#define UI_GPS_SNR_ALL_WEAK 20

typedef enum {
  GPS_SIGNAL_NO_DATA = 0, /* no good NMEA sentence lately */
  GPS_SIGNAL_NO_SATS,     /* data flows, but nothing is tracked */
  GPS_SIGNAL_ALL_WEAK,
  GPS_SIGNAL_WEAK,
  GPS_SIGNAL_OK,
} gps_signal_t;

/* Average SNR of the UI_GPS_TOP_SATS strongest; a missing satellite counts
 * as 0, so one strong satellite does not look like a good signal. */
int ui_gps_top_snr(const int8_t *snr, int n);
gps_signal_t ui_gps_signal(bool nmea_alive, int top_snr);
const char *ui_gps_signal_text(gps_signal_t signal);
