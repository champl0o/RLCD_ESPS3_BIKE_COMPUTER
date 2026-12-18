#pragma once

#include "nmea.h"
#include <math.h>
#include <stdbool.h>
#include <stdint.h>

#define MIN_SPEED 2             // km/h
#define MAX_PLAUSIBLE_KMH 80.0  // a fix or a jump faster than this is a GPS glitch
#define MOTION_CONFIRM_FIXES 3  // fixes in a row needed to switch between riding and standing
#define EARTH_RADIUS_KM 6371.0 // Earth radius in kilometers
#define DEG_TO_RAD (3.141592653589793 / 180.0)

/* The anchor (the last fix a segment was counted to) and the riding/standing state
 * built from the fixes since it. It only means something while fixes come one after
 * another, so a new anchor after trip_break() replaces all of it. */
typedef struct
{
    bool has_anchor;
    double lat, lon;
    double time;
    bool moving;
    uint8_t streak; // fixes in a row that disagree with `moving`, not counted yet
} trip_chain_t;

typedef struct
{
    trip_chain_t chain;
    float max_speed_kmh;
    double total_time;
    // double stopped_time; - placeholder for future use
    double dist_km;
    double moving_time;
    double average_speed;
} trip_t;

const trip_t *trip_get(void);
void trip_reset(void);
/* Pause in recording: the next valid fix only sets the anchor point and time,
 * so the pause duration and the distance to the resume point are not counted. */
void trip_break(void);
void trip_update(double lat, double lon, double speed_kmh, double time, bool valid);
