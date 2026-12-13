#include "ui_text.h"
#include <stddef.h>

const char *ui_hint(ride_ui_state_t state) {
  switch (state) {
  case UI_RIDE_READY:
    return "KEY hold: START REC   BOOT: Main";
  case UI_RIDE_RIDING:
    return "KEY x2: PAUSE   BOOT hold: STOP";
  case UI_RIDE_PAUSED:
    return "KEY x2: RESUME   BOOT hold: STOP";
  case UI_RIDE_SUMMARY:
    return "any key: continue";
  }
  return NULL;
}

const char *ui_summary_title(void) { return "RIDE ENDED"; }

const char *ui_banner_title(banner_t banner) {
  switch (banner) {
  case BANNER_NO_CARD:
    return "NO CARD";
  case BANNER_NO_TIME:
    return "NO TIME";
  case BANNER_START_FAILED:
    return "CANNOT START";
  case BANNER_NONE:
    break;
  }
  return NULL;
}

const char *ui_banner_reason(banner_t banner) {
  switch (banner) {
  case BANNER_NO_CARD:
    return "insert card, then hold KEY";
  case BANNER_NO_TIME:
    return "waiting for GPS or RTC time";
  case BANNER_START_FAILED:
    return "recorder busy, try again";
  case BANNER_NONE:
    break;
  }
  return NULL;
}

bool ui_hint_visible(ride_ui_state_t state, int64_t now_us,
                     int64_t boot_grace_end_us, int64_t last_press_us) {
  if (state == UI_RIDE_SUMMARY || now_us < boot_grace_end_us)
    return true;
  if (last_press_us <= 0)
    return false;

  int64_t since_press_us = now_us - last_press_us;
  return since_press_us >= 0 && since_press_us < UI_HINT_AFTER_PRESS_US;
}

int ui_gps_top_snr(const int8_t *snr, int n) {
  int top[UI_GPS_TOP_SATS] = {0}; /* sorted, strongest first */

  for (int i = 0; i < n; i++) {
    int v = snr[i];
    for (int k = 0; k < UI_GPS_TOP_SATS; k++) {
      if (v > top[k]) {
        int t = top[k];
        top[k] = v;
        v = t;
      }
    }
  }

  int sum = 0;
  for (int k = 0; k < UI_GPS_TOP_SATS; k++)
    sum += top[k];
  return sum / UI_GPS_TOP_SATS;
}

gps_signal_t ui_gps_signal(bool nmea_alive, int top_snr) {
  if (!nmea_alive)
    return GPS_SIGNAL_NO_DATA;
  if (top_snr <= 0)
    return GPS_SIGNAL_NO_SATS;
  if (top_snr < UI_GPS_SNR_ALL_WEAK)
    return GPS_SIGNAL_ALL_WEAK;
  if (top_snr < UI_GPS_SNR_OK)
    return GPS_SIGNAL_WEAK;
  return GPS_SIGNAL_OK;
}

const char *ui_gps_signal_text(gps_signal_t signal) {
  switch (signal) {
  case GPS_SIGNAL_NO_DATA:
    return "NO NMEA: wiring, baud, power";
  case GPS_SIGNAL_NO_SATS:
    return "NO SATELLITES TRACKED";
  case GPS_SIGNAL_ALL_WEAK:
    return "ALL WEAK: jamming or no sky?";
  case GPS_SIGNAL_WEAK:
    return "WEAK: sky view, antenna";
  case GPS_SIGNAL_OK:
    return "SIGNAL OK";
  }
  return NULL;
}
