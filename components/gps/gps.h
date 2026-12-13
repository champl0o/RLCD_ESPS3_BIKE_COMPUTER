#pragma once

#include "driver/uart.h"
#include "esp_log.h"
#include "nmea.h"
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define RX_PIN 44
#define TX_PIN 43

#define UART_NUM UART_NUM_0
#define UART_BUFFER_SIZE 1024

typedef struct {
  bool valid;
  int satellites;
  float hdop;
  float speed_kmh;
  bool course_valid;
  float course_deg;
  double lat, lon;

  double dist_km;
  double moving_time;
  double average_speed;
  double stopped_time;

  uint8_t hh, mm, ss;
  uint8_t day, month, year;

} gps_data_t;

/* Receiver diagnostics for the GPS screen and the log: what the module sees
 * before (and without) a fix. Only $GP sentences, like the rest of the parser. */
#define GPS_MAX_SATS 16

typedef struct {
  uint8_t prn;
  int8_t snr; /* dB-Hz, -1 = in view but not tracked */
  bool used;  /* in the fix solution ($GPGSA) */
} gps_sat_t;

typedef struct {
  bool alive;      /* a good sentence within GPS_STALE_US; set by gps_get_diag */
  char rmc_status; /* 'A', 'V', or 0 before the first $GPRMC */
  uint8_t gga_quality;
  uint8_t fix_type; /* $GPGSA: 1 none, 2 2D, 3 3D; 0 = not seen yet */
  uint8_t sats_in_view;
  uint8_t sats_used;
  uint8_t sat_count; /* entries in sats */
  gps_sat_t sats[GPS_MAX_SATS];
  uint32_t sentences_ok;
  uint32_t checksum_errors; /* includes lines cut at a read boundary */
  int64_t last_rx_us;       /* last good sentence */
  int64_t first_fix_us;     /* time since boot of the first fix; 0 = none yet */
} gps_diag_t;

esp_err_t gps_init(void);
gps_data_t gps_get(void);

typedef void (*gps_cb_t)(const gps_data_t *data);
esp_err_t gps_start(gps_cb_t cb);
void gps_get_diag(gps_diag_t *out);
