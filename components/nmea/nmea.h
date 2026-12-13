#pragma once

#include <stdbool.h>
#include <stdint.h>

#define HDOP_THRESHOLD 4
#define KMH_MULTIPLIER 3.6

typedef struct
{
    bool fix;
    bool time_valid;
    uint8_t hh, mm, ss;
    uint8_t day, month;
    uint16_t year;
    double lat_deg, lon_deg;
    float speed_kmh;
    bool course_valid; /* field 8 present and in [0, 360) */
    float course_deg;  /* true course over ground, 0 = north, clockwise */
} nmea_rmc_t;

typedef struct
{
    bool fix;
    uint8_t fix_quality;
    uint8_t satellites;
    float hdop;
} nmea_gga_t;

#define NMEA_GSV_SATS 4  /* satellites in one $GPGSV message */
#define NMEA_GSA_PRNS 12 /* PRN slots in $GPGSA */

typedef struct
{
    uint8_t prn;
    int8_t snr; /* dB-Hz; -1 = in view but not tracked (empty field) */
} nmea_sat_t;

/* One $GPGSV message: the satellite list comes split over total_msgs messages. */
typedef struct
{
    uint8_t total_msgs;
    uint8_t msg_num; /* 1..total_msgs */
    uint8_t sats_in_view;
    uint8_t count; /* satellites in this message, 0..NMEA_GSV_SATS */
    nmea_sat_t sats[NMEA_GSV_SATS];
} nmea_gsv_t;

typedef struct
{
    uint8_t fix_type; /* 1 = none, 2 = 2D, 3 = 3D */
    uint8_t used_count;
    uint8_t used_prn[NMEA_GSA_PRNS]; /* satellites used in the fix */
} nmea_gsa_t;

/* "$....*HH": XOR of the bytes between '$' and '*' must match the two hex digits. */
bool nmea_checksum_ok(const char *line);

bool nmea_parse_rmc(const char *line, nmea_rmc_t *out);
bool nmea_parse_gga(const char *line, nmea_gga_t *out);
bool nmea_parse_gsv(const char *line, nmea_gsv_t *out);
bool nmea_parse_gsa(const char *line, nmea_gsa_t *out);
