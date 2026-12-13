#include "nmea.h"

#include <stdlib.h>
#include <string.h>

#define NMEA_MAX_LEN 96 /* standard: at most 82 characters */
#define MAX_FIELDS 22 /* GSV: header + 3 + 4 satellites x 4 + signal ID */

static int hex_digit(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    return -1;
}

bool nmea_checksum_ok(const char *line)
{
    if (!line || line[0] != '$')
        return false;

    uint8_t x = 0;
    const char *p = line + 1;
    for (; *p && *p != '*'; p++)
        x ^= (uint8_t)*p;

    if (*p != '*')
        return false;
    int hi = hex_digit(p[1]);
    int lo = hi < 0 ? -1 : hex_digit(p[2]);
    return lo >= 0 && x == (uint8_t)(hi * 16 + lo);
}

/* strsep() leaves NULL for fields the sentence does not have. */
static const char *field(char **parts, int i)
{
    return parts[i] ? parts[i] : "";
}

/* Two digit characters → number, otherwise -1. */
static int two_digits(const char *s)
{
    if (s[0] < '0' || s[0] > '9' || s[1] < '0' || s[1] > '9')
        return -1;
    return (s[0] - '0') * 10 + (s[1] - '0');
}

/* ddmm.mmmm / dddmm.mmmm → decimal degrees. */
static double to_deg(const char *v, const char *hemi)
{
    double raw = atof(v);
    int deg = (int)(raw / 100);
    double d = deg + (raw - deg * 100) / 60.0;
    return (hemi[0] == 'S' || hemi[0] == 'W') ? -d : d;
}

/* Checks the sum, copies the line into buf (strsep ruins it), strips "*HH",
 * splits on commas. The input line is left unchanged. */
static bool split(const char *line, const char *type, char *buf, char **parts)
{
    if (!line || strlen(line) >= NMEA_MAX_LEN || !nmea_checksum_ok(line))
        return false;

    strcpy(buf, line);
    *strchr(buf, '*') = '\0';

    char *p = buf;
    for (int i = 0; i < MAX_FIELDS && p; i++)
        parts[i] = strsep(&p, ",");

    return strcmp(parts[0], type) == 0;
}

bool nmea_parse_rmc(const char *line, nmea_rmc_t *out)
{
    char buf[NMEA_MAX_LEN];
    char *parts[MAX_FIELDS] = {0};
    if (!split(line, "$GPRMC", buf, parts) || !parts[9])
        return false;

    nmea_rmc_t r = {0};
    r.fix = field(parts, 2)[0] == 'A';

    const char *t = field(parts, 1);
    const char *d = field(parts, 9);
    if (strlen(t) >= 6 && strlen(d) == 6)
    {
        int hh = two_digits(t), mm = two_digits(t + 2), ss = two_digits(t + 4);
        int dd = two_digits(d), mo = two_digits(d + 2), yy = two_digits(d + 4);
        if (hh >= 0 && mm >= 0 && ss >= 0 && dd >= 0 && mo >= 0 && yy >= 0)
        {
            r.hh = hh;
            r.mm = mm;
            r.ss = ss;
            r.day = dd;
            r.month = mo;
            r.year = 2000 + yy;
            r.time_valid = true;
        }
    }

    if (r.fix)
    {
        if (!field(parts, 3)[0] || !field(parts, 5)[0])
            return false;
        r.lat_deg = to_deg(field(parts, 3), field(parts, 4));
        r.lon_deg = to_deg(field(parts, 5), field(parts, 6));
        r.speed_kmh = atof(field(parts, 7)) * KMH_MULTIPLIER / 1.944f; /* knots → km/h */

        /* an empty field means "unknown", not 0 degrees */
        const char *c = field(parts, 8);
        if (c[0])
        {
            char *end;
            double v = strtod(c, &end);
            if (*end == '\0' && v >= 0.0 && v < 360.0)
            {
                r.course_valid = true;
                r.course_deg = (float)v;
            }
        }
    }

    *out = r;
    return true;
}

bool nmea_parse_gga(const char *line, nmea_gga_t *out)
{
    char buf[NMEA_MAX_LEN];
    char *parts[MAX_FIELDS] = {0};
    if (!split(line, "$GPGGA", buf, parts) || !parts[8])
        return false;

    nmea_gga_t g = {0};
    g.fix_quality = atoi(field(parts, 6));
    g.satellites = atoi(field(parts, 7));
    g.hdop = atof(field(parts, 8));
    if (g.hdop > HDOP_THRESHOLD)
        g.fix = false;
    else
        g.fix = true;

    *out = g;
    return true;
}

bool nmea_parse_gsv(const char *line, nmea_gsv_t *out)
{
    char buf[NMEA_MAX_LEN];
    char *parts[MAX_FIELDS] = {0};
    if (!split(line, "$GPGSV", buf, parts) || !parts[3])
        return false;

    nmea_gsv_t g = {0};
    g.total_msgs = atoi(field(parts, 1));
    g.msg_num = atoi(field(parts, 2));
    g.sats_in_view = atoi(field(parts, 3));
    if (g.msg_num < 1 || g.msg_num > g.total_msgs)
        return false;

    /* How many satellites this message carries comes from the count, not from
     * the fields: NMEA 4.10 puts a signal ID after the last one. */
    int n = g.sats_in_view - (g.msg_num - 1) * NMEA_GSV_SATS;
    if (n > NMEA_GSV_SATS)
        n = NMEA_GSV_SATS;
    for (int i = 0; i < n; i++)
    {
        const int f = 4 + i * 4; /* PRN, elevation, azimuth, SNR */
        if (!parts[f])
            break;
        const char *snr = field(parts, f + 3);
        g.sats[i].prn = atoi(parts[f]);
        g.sats[i].snr = snr[0] ? atoi(snr) : -1;
        g.count++;
    }

    *out = g;
    return true;
}

bool nmea_parse_gsa(const char *line, nmea_gsa_t *out)
{
    char buf[NMEA_MAX_LEN];
    char *parts[MAX_FIELDS] = {0};
    if (!split(line, "$GPGSA", buf, parts) || !parts[2])
        return false;

    nmea_gsa_t g = {0};
    g.fix_type = atoi(field(parts, 2));
    for (int i = 0; i < NMEA_GSA_PRNS; i++)
    {
        const char *prn = field(parts, 3 + i);
        if (prn[0])
            g.used_prn[g.used_count++] = atoi(prn);
    }

    *out = g;
    return true;
}
