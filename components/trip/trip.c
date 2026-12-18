#include "trip.h"

static trip_t trip = {0};

static double haversine_distance(double lat1, double lon1, double lat2, double lon2);

static bool is_moving(double speed_kmh)
{
    return speed_kmh > MIN_SPEED; // km/h
}

/* The fix becomes the anchor; the compound literal also clears the streak, so a
 * half-made decision from before a break cannot leak into what follows. */
static void set_anchor(double lat, double lon, double time, bool moving)
{
    trip.chain = (trip_chain_t){
        .has_anchor = true, .lat = lat, .lon = lon, .time = time, .moving = moving};
}

static void update_trip_average_speed(void)
{
    if (trip.moving_time > 0)
        trip.average_speed = trip.dist_km / (trip.moving_time / 3600.0); // km/h
}
static void update_trip_max_speed(double speed_kmh)
{
    if (speed_kmh > trip.max_speed_kmh)
        trip.max_speed_kmh = speed_kmh;
}

/* Counts the segment from the anchor to this fix as riding or standing and makes the
 * fix the new anchor. A riding segment faster than MAX_PLAUSIBLE_KMH is a position
 * jump: only its time goes into total_time. */
static void commit_segment(double lat, double lon, double speed_kmh, double time)
{
    const double seconds = time - trip.chain.time;
    trip.total_time += seconds;
    if (trip.chain.moving)
    {
        const double km = haversine_distance(trip.chain.lat, trip.chain.lon, lat, lon);
        if (km / (seconds / 3600.0) <= MAX_PLAUSIBLE_KMH)
        {
            trip.dist_km += km;
            trip.moving_time += seconds;
            update_trip_max_speed(speed_kmh);
        }
    }
    update_trip_average_speed();
    set_anchor(lat, lon, time, trip.chain.moving);
}

const trip_t *trip_get(void)
{
    return &trip;
}

void trip_reset(void)
{
    trip = (trip_t){0};
}

void trip_break(void)
{
    trip.chain.has_anchor = false;
}

void trip_update(double lat, double lon, double speed_kmh, double time, bool valid)
{
    if (!valid || speed_kmh > MAX_PLAUSIBLE_KMH)
        return;
    if (!trip.chain.has_anchor)
    {
        set_anchor(lat, lon, time, is_moving(speed_kmh));
        return;
    }
    if (is_moving(speed_kmh) != trip.chain.moving)
    {
        /* Not trusted yet: the anchor stays put, so once the change is confirmed the
         * whole stretch since it is counted, and if it is not, nothing was. */
        if (++trip.chain.streak < MOTION_CONFIRM_FIXES)
            return;
        trip.chain.moving = !trip.chain.moving;
    }
    commit_segment(lat, lon, speed_kmh, time);
}

static double haversine_distance(double lat1, double lon1, double lat2, double lon2)
{
    double dlat = (lat2 - lat1) * DEG_TO_RAD;
    double dlon = (lon2 - lon1) * DEG_TO_RAD;
    double a = (sin(dlat / 2) * sin(dlat / 2)) +
               (cos(lat1 * DEG_TO_RAD) * cos(lat2 * DEG_TO_RAD)) *
                   (sin(dlon / 2) * sin(dlon / 2));
    double c = 2 * atan2(sqrt(a), sqrt(1 - a));
    return EARTH_RADIUS_KM * c;
}
