#include "../../components/trip/trip.c"
#include "unity.h"

/* 1 m along a meridian ≈ 8.9932e-6° of latitude (Earth radius 6371 km). */
#define DEG_PER_10_M 0.0000899322
#define DEG_PER_M (DEG_PER_10_M / 10.0)

void setUp(void) { trip_reset(); }

void tearDown(void) {}

void test_trip_moving_adds_distance(void) {
  trip_update(50.0, 50.0, 10.0, 0.0, true);
  trip_update(50.0, 50.0001, 10.0, 10.0, true);
  const trip_t *trip_data = trip_get();
  TEST_ASSERT_NOT_NULL(trip_data);
  TEST_ASSERT(trip_data->dist_km > 0.0);
}

void test_one_degree_of_latitude_is_about_111_km(void) {
  TEST_ASSERT_DOUBLE_WITHIN(0.5, 111.19, haversine_distance(50.0, 30.0, 51.0, 30.0));
}

void test_distance_matches_known_ten_second_run(void) {
  /* 36 km/h = 10 m/s, ten seconds of riding = 100 m. */
  trip_update(50.0, 30.0, 36.0, 0.0, true);
  for (int s = 1; s <= 10; s++)
    trip_update(50.0 + s * DEG_PER_10_M, 30.0, 36.0, s, true);

  const trip_t *t = trip_get();
  TEST_ASSERT_DOUBLE_WITHIN(0.002, 0.100, t->dist_km);
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, 10.0, t->moving_time);
  TEST_ASSERT_DOUBLE_WITHIN(1.0, 36.0, t->average_speed);
}

void test_first_fix_sets_position_without_distance_jump(void) {
  trip_update(50.0, 30.0, 30.0, 100.0, true);
  const trip_t *t = trip_get();
  TEST_ASSERT_TRUE(t->chain.has_anchor);
  TEST_ASSERT_EQUAL_DOUBLE(0.0, t->dist_km);
  TEST_ASSERT_EQUAL_DOUBLE(0.0, t->moving_time);
}

void test_invalid_fix_changes_nothing(void) {
  trip_update(50.0, 30.0, 30.0, 0.0, true);
  trip_update(60.0, 40.0, 30.0, 5.0, false);
  const trip_t *t = trip_get();
  TEST_ASSERT_EQUAL_DOUBLE(0.0, t->dist_km);
  TEST_ASSERT_EQUAL_DOUBLE(0.0, t->total_time);
}

void test_standing_still_counts_time_but_not_moving_time(void) {
  trip_update(50.0, 30.0, 0.0, 0.0, true);
  trip_update(50.0, 30.0, 0.0, 30.0, true);
  const trip_t *t = trip_get();
  TEST_ASSERT_EQUAL_DOUBLE(0.0, t->dist_km);
  TEST_ASSERT_EQUAL_DOUBLE(0.0, t->moving_time);
  TEST_ASSERT_EQUAL_DOUBLE(30.0, t->total_time);
}

void test_gps_drift_below_min_speed_does_not_add_distance(void) {
  trip_update(50.0, 30.0, 0.5, 0.0, true);
  for (int s = 1; s <= 20; s++) {
    double jitter = (s % 2 ? 1 : -1) * 0.00002;
    trip_update(50.0 + jitter, 30.0 - jitter, 0.5, s, true);
  }
  TEST_ASSERT_EQUAL_DOUBLE(0.0, trip_get()->dist_km);
}

void test_max_speed_is_tracked_only_while_moving(void) {
  trip_update(50.0, 30.0, 10.0, 0.0, true);
  trip_update(50.0 + DEG_PER_10_M, 30.0, 25.0, 1.0, true);
  trip_update(50.0 + 2 * DEG_PER_10_M, 30.0, 12.0, 2.0, true);
  trip_update(50.0 + 2 * DEG_PER_10_M, 30.0, 1.0, 3.0, true);
  TEST_ASSERT_EQUAL_FLOAT(25.0f, trip_get()->max_speed_kmh);
}

void test_reset_clears_everything(void) {
  trip_update(50.0, 30.0, 36.0, 0.0, true);
  trip_update(50.001, 30.0, 36.0, 10.0, true);
  trip_reset();
  const trip_t *t = trip_get();
  TEST_ASSERT_FALSE(t->chain.has_anchor);
  TEST_ASSERT_EQUAL_DOUBLE(0.0, t->dist_km);
  TEST_ASSERT_EQUAL_DOUBLE(0.0, t->moving_time);
}

/* Known limit: after losing the fix the very first point adds the whole gap to
 * moving_time, although we do not know whether we were riding. A gap policy is needed. */
void test_long_fix_gap_is_not_counted_as_moving_time(void) {
  TEST_IGNORE_MESSAGE("known limitation: no policy for a lost-fix gap yet");
  trip_update(50.0, 30.0, 36.0, 0.0, true);
  trip_update(50.0 + DEG_PER_10_M, 30.0, 36.0, 1.0, true);
  trip_update(50.0 + 2 * DEG_PER_10_M, 30.0, 36.0, 61.0, true);
  TEST_ASSERT_DOUBLE_WITHIN(2.0, 2.0, trip_get()->moving_time);
}

/* Pause: after trip_break the first fix only sets the anchor point, so the duration
 * of the pause and the distance to where riding resumed do not end up in the totals. */
void test_trip_break_reanchors_without_adding_the_pause(void) {
  /* 72 km/h = 20 m/s: 20 m every second. */
  trip_update(50.0, 30.0, 72.0, 0.0, true);
  for (int s = 1; s <= 5; s++)
    trip_update(50.0 + s * 2 * DEG_PER_10_M, 30.0, 72.0, s, true);
  const double dist_before = trip_get()->dist_km;
  const double moving_before = trip_get()->moving_time;

  trip_break();
  /* After 60 s, 11 km from the previous point. */
  trip_update(50.1, 30.0, 72.0, 65.0, true);
  TEST_ASSERT_EQUAL_DOUBLE(dist_before, trip_get()->dist_km);
  TEST_ASSERT_EQUAL_DOUBLE(moving_before, trip_get()->moving_time);

  /* Counting then continues as usual from the new point. */
  trip_update(50.1 + 2 * DEG_PER_10_M, 30.0, 72.0, 66.0, true);
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, moving_before + 1.0, trip_get()->moving_time);
  TEST_ASSERT_DOUBLE_WITHIN(0.002, dist_before + 0.020, trip_get()->dist_km);
}

/* A stop at a light: the fix drifts 1 m/s for a minute. When riding really resumes,
 * only the ridden metres count, not the drift collected while standing. */
void test_drift_during_a_stop_is_not_counted_when_riding_resumes(void) {
  trip_update(50.0, 30.0, 20.0, 0.0, true);
  for (int s = 1; s <= 60; s++)
    trip_update(50.0 + s * DEG_PER_M, 30.0, 0.0, s, true);
  /* 18 km/h = 5 m/s for three seconds: 15 m. */
  const double stop_lat = 50.0 + 60 * DEG_PER_M;
  for (int s = 1; s <= 3; s++)
    trip_update(stop_lat + s * 5 * DEG_PER_M, 30.0, 18.0, 60 + s, true);

  TEST_ASSERT_DOUBLE_WITHIN(0.001, 0.015, trip_get()->dist_km);
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, 3.0, trip_get()->moving_time);
}

/* Doppler noise while standing: two fixes in a row above MIN_SPEED do not start a ride. */
void test_speed_spikes_while_standing_add_nothing(void) {
  trip_update(50.0, 30.0, 0.5, 0.0, true);
  for (int s = 1; s <= 60; s++) {
    const double speed = (s == 30 || s == 31) ? 3.0 : 0.5;
    trip_update(50.0 + s * DEG_PER_M, 30.0, speed, s, true);
  }
  TEST_ASSERT_EQUAL_DOUBLE(0.0, trip_get()->dist_km);
  TEST_ASSERT_EQUAL_DOUBLE(0.0, trip_get()->moving_time);
}

/* 36 km/h cannot drop to 0 for a second: two fixes reporting 0 while the position keeps
 * moving are a dropout, and the ride through them is counted in full. */
void test_short_speed_dropout_while_riding_keeps_distance_and_time(void) {
  trip_update(50.0, 30.0, 36.0, 0.0, true);
  for (int s = 1; s <= 10; s++) {
    const double speed = (s == 4 || s == 5) ? 0.0 : 36.0;
    trip_update(50.0 + s * DEG_PER_10_M, 30.0, speed, s, true);
  }
  TEST_ASSERT_DOUBLE_WITHIN(0.002, 0.100, trip_get()->dist_km);
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, 10.0, trip_get()->moving_time);
}

/* A fix 1 km away one second later means 3600 km/h: the jump is not counted, and
 * counting goes on from the new point. */
void test_jump_faster_than_max_plausible_speed_is_not_counted(void) {
  trip_update(50.0, 30.0, 36.0, 0.0, true);
  for (int s = 1; s <= 5; s++)
    trip_update(50.0 + s * DEG_PER_10_M, 30.0, 36.0, s, true);
  const double jump_lat = 50.0 + 5 * DEG_PER_10_M + 100 * DEG_PER_10_M;
  trip_update(jump_lat, 30.0, 36.0, 6.0, true);
  for (int s = 1; s <= 2; s++)
    trip_update(jump_lat + s * DEG_PER_10_M, 30.0, 36.0, 6 + s, true);

  TEST_ASSERT_DOUBLE_WITHIN(0.002, 0.070, trip_get()->dist_km);
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, 7.0, trip_get()->moving_time);
}

/* A fix reporting more than MAX_PLAUSIBLE_KMH is a glitch: it does not reach max speed,
 * and the distance through it is still counted from the next fix. */
void test_fix_reporting_impossible_speed_is_ignored(void) {
  trip_update(50.0, 30.0, 36.0, 0.0, true);
  for (int s = 1; s <= 5; s++) {
    const double speed = s == 3 ? 250.0 : 36.0;
    trip_update(50.0 + s * DEG_PER_10_M, 30.0, speed, s, true);
  }
  TEST_ASSERT_EQUAL_FLOAT(36.0f, trip_get()->max_speed_kmh);
  TEST_ASSERT_DOUBLE_WITHIN(0.002, 0.050, trip_get()->dist_km);
}

/* Two slow fixes before a pause are a half-made decision about stopping. After the pause
 * it must not carry over and turn the first noisy fix into the start of a ride. */
void test_pending_motion_change_does_not_survive_trip_break(void) {
  trip_update(50.0, 30.0, 36.0, 0.0, true);
  for (int s = 1; s <= 3; s++)
    trip_update(50.0 + s * DEG_PER_10_M, 30.0, 36.0, s, true);
  trip_update(50.0 + 3 * DEG_PER_10_M, 30.0, 0.0, 4.0, true);
  trip_update(50.0 + 3 * DEG_PER_10_M, 30.0, 0.0, 5.0, true);
  const double dist_before = trip_get()->dist_km;
  const double moving_before = trip_get()->moving_time;

  trip_break();
  /* Resume while standing somewhere else; the second fix is a 3 km/h spike. */
  trip_update(50.2, 30.0, 0.5, 100.0, true);
  trip_update(50.2 + DEG_PER_M, 30.0, 3.0, 101.0, true);
  trip_update(50.2 + 2 * DEG_PER_M, 30.0, 0.5, 102.0, true);

  TEST_ASSERT_EQUAL_DOUBLE(dist_before, trip_get()->dist_km);
  TEST_ASSERT_EQUAL_DOUBLE(moving_before, trip_get()->moving_time);
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_trip_moving_adds_distance);
  RUN_TEST(test_one_degree_of_latitude_is_about_111_km);
  RUN_TEST(test_distance_matches_known_ten_second_run);
  RUN_TEST(test_first_fix_sets_position_without_distance_jump);
  RUN_TEST(test_invalid_fix_changes_nothing);
  RUN_TEST(test_standing_still_counts_time_but_not_moving_time);
  RUN_TEST(test_gps_drift_below_min_speed_does_not_add_distance);
  RUN_TEST(test_max_speed_is_tracked_only_while_moving);
  RUN_TEST(test_reset_clears_everything);
  RUN_TEST(test_trip_break_reanchors_without_adding_the_pause);
  RUN_TEST(test_drift_during_a_stop_is_not_counted_when_riding_resumes);
  RUN_TEST(test_speed_spikes_while_standing_add_nothing);
  RUN_TEST(test_short_speed_dropout_while_riding_keeps_distance_and_time);
  RUN_TEST(test_jump_faster_than_max_plausible_speed_is_not_counted);
  RUN_TEST(test_fix_reporting_impossible_speed_is_ignored);
  RUN_TEST(test_pending_motion_change_does_not_survive_trip_break);
  RUN_TEST(test_long_fix_gap_is_not_counted_as_moving_time);
  return UNITY_END();
}
